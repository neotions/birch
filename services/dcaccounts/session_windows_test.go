//go:build windows && bittitan

package main

import (
	"birch.local/dcaccounts/internal/accounts"
	"birch.local/dcaccounts/internal/matchmaking"
	"bufio"
	"bytes"
	"context"
	"crypto/ed25519"
	"crypto/tls"
	"errors"
	"net"
	"os"
	"strings"
	"sync/atomic"
	"testing"
	"time"
)

func TestProtectedGameSession(t *testing.T) {
	t.Setenv("AppData", t.TempDir())
	pin := [32]byte{1}
	token := randomString(32)
	if err := saveSession(pin, token); err != nil {
		t.Fatal(err)
	}
	raw, err := os.ReadFile(sessionFile(pin))
	if err != nil || bytes.Contains(raw, []byte(token)) {
		t.Fatal("session must be encrypted")
	}
	if loadSession(pin) != token || loadSession([32]byte{2}) != "" {
		t.Fatal("session not bound to server")
	}
	record := token + " embed/avatars/4.png"
	if saveSession(pin, record) != nil || loadSessionRecord(pin) != record || loadSession(pin) != token {
		t.Fatal("only the token should be used to resume a session with an avatar")
	}
	if err = saveSession(pin, ""); err != nil || loadSession(pin) != "" {
		t.Fatal("session not cleared")
	}
}

func TestRememberedProfileLoopback(t *testing.T) {
	t.Setenv("AppData", t.TempDir())
	s, id := testCareer(t)
	config, pin, err := sessionTLS()
	if err != nil {
		t.Fatal(err)
	}
	server, err := tls.Listen("tcp4", "127.0.0.1:0", config)
	if err != nil {
		t.Fatal(err)
	}
	defer server.Close()
	endpoint := party{address: server.Addr().(*net.TCPAddr).AddrPort(), pin: pin, key: "server"}
	rooms := &matchmaking.Directory[*accountHost]{}
	h := &accountHost{users: accounts.New(s, rooms.NameInUse), rooms: rooms, config: hostConfig{serverKey: []byte{1}}, party: endpoint}
	done := make(chan struct{})
	go func() {
		defer close(done)
		for {
			conn, e := server.Accept()
			if e != nil {
				return
			}
			h.handle(t.Context(), conn)
			conn.Close()
		}
	}()
	defer func() { server.Close(); <-done }()
	token, err := s.IssueSession(id)
	const path = "embed/avatars/4.png"
	if err != nil || saveSession(pin, token+" "+path) != nil {
		t.Fatal("session setup")
	}
	ready := make(chan string, 1)
	avatar := profileAvatar{owner: endpoint.localOwner(id), path: path, ready: ready}
	command := func(action string) string {
		return endpoint.profileCommand(t.Context(), "ACCOUNT "+endpoint.localOwner(id)+" "+action, &avatar)
	}
	if state := command("SAVE 0 0 15 Scout"); !strings.Contains(state, " 1 15 Scout|") || strings.Contains(state, path) {
		t.Fatal("sync")
	}
	pixels := strings.Repeat("0080ff", 24*24)
	ready <- pixels
	if state := command("GET"); !strings.HasSuffix(state, "| AVATAR "+pixels) || len(state) > 4096 {
		t.Fatal("thumbnail did not arrive on the next profile refresh")
	}
	if strings.Contains(command("GET"), "AVATAR") {
		t.Fatal("resent thumbnail on an unchanged profile")
	}
	if got := endpoint.profileCommand(t.Context(), "ACCOUNT "+endpoint.localOwner("999")+" SAVE 0 1 25 Wrong", &avatar); got != "CHANGED" {
		t.Fatal(got)
	}
	if command("ROUND") != "ERROR" || command("AI stale 1 0 1") != "EXPIRED" {
		t.Fatal("retired local modes still earn rewards")
	}
	if got := command("RENAME Pilot_2"); !strings.HasPrefix(got, "STATE "+endpoint.localOwner(id)+" Pilot_2 ") || !strings.Contains(got, " 1 15 Scout|") {
		t.Fatal("rename lost classes or identity")
	}
	if command("LOGOUT") != "SIGNEDOUT" || loadSessionRecord(pin) != "" || avatar.owner != "" {
		t.Fatal("logout")
	}
}

func TestRememberedOwnerMustMatchJoin(t *testing.T) {
	t.Setenv("AppData", t.TempDir())
	store, first := testCareer(t)
	rooms := &matchmaking.Directory[*accountHost]{}
	users := accounts.New(store, rooms.NameInUse)
	second, _, err := users.Confirm(t.Context(), "8", "Pilot_B")
	if err != nil {
		t.Fatal(err)
	}
	token, err := users.IssueSession(second)
	if err != nil {
		t.Fatal(err)
	}
	_, key, err := ed25519.GenerateKey(nil)
	if err != nil {
		t.Fatal(err)
	}
	cfg := hostConfig{serverKey: key}
	var issued atomic.Int32
	room := &accountHost{config: cfg, online: func() int32 { return 0 }, issue: func(owner, name string) (string, error) {
		if owner != second || name != "Pilot_B" {
			return "", errProtocol
		}
		issued.Add(1)
		return "abc", nil
	}}
	rooms.Set(matchmaking.Domination, room)
	rooms.Set(matchmaking.Featured, room)
	p := startParty(t, &accountHost{config: cfg, rooms: rooms, users: users})
	if err = saveSession(p.pin, token+" embed/avatars/4.png"); err != nil || rememberedOwner(p.pin) != "UNKNOWN" {
		t.Fatal("legacy token selected an unverified class")
	}
	if err = saveSession(p.pin, token+" "+second+" embed/avatars/4.png"); err != nil || rememberedOwner(p.pin) != "OWNER "+p.localOwner(second) {
		t.Fatal("wrong offline owner")
	}
	if rememberedOwner([32]byte{9}) != "SIGNEDOUT" {
		t.Fatal("wrong server restored classes")
	}
	for index, mode := range []string{"domination", "eden"} {
		for _, owner := range []string{p.localOwner(first), (party{pin: [32]byte{9}}).localOwner(second), ""} {
			if _, e := p.requestTicket(t.Context(), mode, "Flight_1 "+owner, nil); !errors.Is(e, accounts.ErrChanged) {
				t.Fatal("unbound or different owner admitted", e)
			}
		}
		if issued.Load() != int32(index) {
			t.Fatal("stale pilot received a ticket")
		}
		copy := p
		if got, e := copy.requestTicket(t.Context(), mode, "Pilot_B "+p.localOwner(second), nil); e != nil || got != "abc" || issued.Load() != int32(index+1) {
			t.Fatal("current pilot not placed", e)
		}
	}
	if e := users.Logout(token); e != nil {
		t.Fatal(e)
	}
	if _, e := p.requestTicket(t.Context(), "domination", "Pilot_B "+p.localOwner(second), nil); !errors.Is(e, accounts.ErrSignedOut) {
		t.Fatal("expired session reused", e)
	}
}

func TestCanceledProfileGetDoesNotPersistLogin(t *testing.T) {
	t.Setenv("AppData", t.TempDir())
	cfg, pin, err := sessionTLS()
	if err != nil {
		t.Fatal(err)
	}
	listener, err := tls.Listen("tcp4", loopback+":0", cfg)
	if err != nil {
		t.Fatal(err)
	}
	defer listener.Close()
	p := party{address: listener.Addr().(*net.TCPAddr).AddrPort(), pin: pin, key: "server"}
	ctx, cancel := context.WithTimeout(t.Context(), 5*time.Second)
	defer cancel()
	done := make(chan string, 1)
	go func() { done <- p.profileExchange(ctx, "GET", &profileAvatar{}, randomString(32)+" 7") }()
	conn, err := listener.Accept()
	if err != nil {
		t.Fatal(err)
	}
	defer conn.Close()
	conn.SetDeadline(time.Now().Add(5 * time.Second))
	if request, e := readLine(bufio.NewReader(conn)); e != nil || !strings.HasPrefix(request, "USER PROFILE ") {
		t.Fatal("missing initial GET", e)
	}
	if loadSessionRecord(pin) != "" {
		t.Fatal("saved before initial GET returned")
	}
	cancel()
	if <-done != "OFFLINE" || loadSessionRecord(pin) != "" {
		t.Fatal("cancel persisted an unfinished sign-in")
	}
}
