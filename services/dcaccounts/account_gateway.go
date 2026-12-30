package main

import (
	"bufio"
	"context"
	"crypto/sha256"
	"errors"
	"fmt"
	"net"
	"strings"
	"time"

	"birch.local/dcaccounts/internal/accounts"
	"birch.local/dcaccounts/internal/gateway"
	"birch.local/dcaccounts/internal/matchmaking"
)

// Verify on the gateway. Only this process holds the verifier, Discord
// response and access token. Neither tickets nor player lists contain them.
func (h *accountHost) verify(ctx context.Context, conn net.Conn, r *bufio.Reader) (string, discordUser, bool) {
	var provider discordUser
	if h.config.discord.clientID == "" {
		fmt.Fprintln(conn, "DISABLED")
		return "", provider, false
	}
	conn.SetDeadline(time.Now().Add(loginTimeout))
	verifier := randomString(32)
	sum := sha256.Sum256([]byte(verifier))
	fmt.Fprintf(conn, "AUTH %s %s\n", h.config.discord.clientID, rawURL.EncodeToString(sum[:]))
	line, err := readLine(r)
	code, ok := strings.CutPrefix(line, "CODE ")
	if err != nil || !ok || !validDiscordCode(code) {
		return "", provider, false
	}
	subject, err := h.config.discord.identifyAccount(ctx, code, verifier, &provider)
	if err != nil || !validDiscordID(subject) {
		fmt.Fprintln(conn, "REJECTED")
		return "", provider, false
	}
	return subject, provider, true
}

func (h *accountHost) userRequest(ctx context.Context, conn net.Conn, r *bufio.Reader, line string) {
	if h.users == nil || h.config.serverKey == nil {
		return
	}
	op, tail, ok := strings.Cut(line, " ")
	if !ok {
		return
	}
	if op == "PROFILE" {
		token, request, found := strings.Cut(tail, " ")
		if !found {
			return
		}
		check, cancel := context.WithTimeout(ctx, 4*time.Second)
		defer cancel()
		fmt.Fprintln(conn, gateway.Profile(check, h.users, token, request))
		return
	}
	if op != "login@"+gameVersion {
		fmt.Fprintln(conn, "VERSION", gameVersion)
		return
	}
	if !h.party.authorize(tail) {
		return
	}
	subject, provider, ok := h.verify(ctx, conn, r)
	if !ok {
		return
	}

	// The verified subject remains scoped to this one open TLS request.
	// Closing the helper before NAME discards it without creating an account.
	conn.SetDeadline(time.Now().Add(loginTimeout))
	id, _, err := h.users.Lookup(ctx, subject)
	prompt := "NAME_REQUIRED"
	for id == "" && err == nil {
		if _, err := fmt.Fprintln(conn, prompt); err != nil {
			return
		}
		response, e := readLine(r)
		display, ok := strings.CutPrefix(response, "NAME ")
		if e != nil || !ok {
			return
		}
		check, cancel := context.WithTimeout(ctx, 4*time.Second)
		id, _, err = h.users.Confirm(check, subject, display)
		cancel()
		if errors.Is(err, accounts.ErrNameTaken) || errors.Is(err, accounts.ErrInvalidName) {
			prompt = gateway.NameError(err)
			err = nil
		}
	}
	if err != nil {
		fmt.Fprintln(conn, "ACCOUNT_UNAVAILABLE")
		return
	}
	token, err := h.users.IssueSession(id)
	if err != nil {
		fmt.Fprintln(conn, "ACCOUNT_UNAVAILABLE")
		return
	}
	fmt.Fprintf(conn, "SESSION %s %s\nAVATAR %s\n", token, id, provider.avatarPath())
}

func (h *accountHost) Population() int { return int(h.online()) }
func (h *accountHost) NameInUse(ctx context.Context, name string) (bool, error) {
	if h.nameInUse == nil {
		return false, errProtocol
	}
	return h.nameInUse(ctx, name)
}

// Placement admits only a verified service session. The account and name
// are read under the same coordination as rename. The room owns the ticket.
func (h *accountHost) place(conn net.Conn, which matchmaking.Room, request string) {
	op, tail, _ := strings.Cut(request, " ")
	if op != "resume@"+gameVersion {
		fmt.Fprintln(conn, "VERSION", gameVersion)
		return
	}
	key, credentials, ok := strings.Cut(tail, " ")
	token, owner, scoped := strings.Cut(credentials, " ")
	if !ok || !h.party.authorize(key) || h.users == nil {
		return
	}
	if !scoped || !validDiscordID(owner) {
		fmt.Fprintln(conn, "CHANGED")
		return
	}
	room, available := h.rooms.Select(which, roomLimit(which))
	if room == nil {
		fmt.Fprintln(conn, "UNAVAILABLE")
		return
	}
	if !available {
		fmt.Fprintln(conn, "FULL")
		return
	}
	ticket, err := h.users.Issue(token, owner, room.issue)
	switch {
	case errors.Is(err, accounts.ErrChanged):
		fmt.Fprintln(conn, "CHANGED")
	case errors.Is(err, accounts.ErrSignedOut):
		fmt.Fprintln(conn, "SIGNEDOUT")
	case err != nil:
		fmt.Fprintln(conn, "BUSY")
	default:
		room.writeTicket(conn, ticket)
	}
}

func (h *accountHost) writeTicket(conn net.Conn, ticket string) {
	if h.config.serverKey == nil {
		fmt.Fprintln(conn, "TICKET", ticket)
		return
	}
	key := h.access.issue()
	if key == "" {
		fmt.Fprintln(conn, "BUSY")
		return
	}
	fmt.Fprintln(conn, "TICKET", ticket, key)
}
