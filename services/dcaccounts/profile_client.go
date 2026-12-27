package main

import (
	"bufio"
	"context"
	"fmt"
	"os"
	"strings"
	"time"
)

// The game helper keeps session credentials out of game messages and argv.
func profileClient(ctx context.Context) {
	input := bufio.NewReaderSize(os.Stdin, maxLine)
	var avatar profileAvatar
	for {
		request, err := readLine(input)
		if err != nil {
			return
		}
		p, err := multiplayerEndpoint(ctx)
		if err != nil {
			fmt.Println("OFFLINE")
			continue
		}
		fmt.Println(p.profileCommand(ctx, request, &avatar))
	}
}

// The optional image path lives inside the same protected record as its session.
// A join or profile request must only send the token.
func profileSession(token string, r *bufio.Reader) string {
	line, err := readLine(r)
	if path, ok := strings.CutPrefix(line, "AVATAR "); err == nil && ok && avatarPathPattern.MatchString(path) {
		return token + " " + path
	}
	return token
}

func loadSession(pin [32]byte) string {
	token, _, _ := strings.Cut(loadSessionRecord(pin), " ")
	return token
}

// Local presets and queued awards belong to one installation and account.
// The server still receives its original numeric ID and checks it against the session.
func (p party) localOwner(id string) string {
	return rawURL.EncodeToString(p.pin[:]) + "." + id
}

func (p party) profileRequest(request string) (string, bool) {
	rest, tagged := strings.CutPrefix(request, "ACCOUNT ")
	if !tagged {
		return request, true
	}
	owner, action, ok := strings.Cut(rest, " ")
	id, same := strings.CutPrefix(owner, p.localOwner(""))
	if !ok || !same || id == "" {
		return "", false
	}
	return "ACCOUNT " + id + " " + action, true
}

func (p party) profileCommand(ctx context.Context, request string, avatar *profileAvatar) string {
	request, same := p.profileRequest(request)
	if !same {
		return "CHANGED"
	}
	var err error
	record := loadSessionRecord(p.pin)
	if name, ok := strings.CutPrefix(request, "LOGIN "); ok {
		record, err = p.requestTicket(ctx, "profile", name, func(url string) error { fmt.Println("OPEN", url); return nil })
		if err != nil {
			return "FAIL " + err.Error()
		}
		if saveSession(p.pin, record) != nil {
			return "FAIL Cannot remember this session."
		}
		request = "GET"
	}
	token, path, _ := strings.Cut(record, " ")
	if len(token) != 43 {
		*avatar = profileAvatar{}
		return "SIGNEDOUT"
	}
	conn, err := p.dial(ctx)
	if err != nil {
		return "OFFLINE"
	}
	defer conn.Close()
	conn.SetDeadline(time.Now().Add(5 * time.Second))
	if _, err = fmt.Fprintln(conn, "DOM PROFILE", token, request); err != nil {
		return "OFFLINE"
	}
	reply, err := readLine(bufio.NewReaderSize(conn, maxLine))
	if err != nil {
		return "OFFLINE"
	}
	if reply == "SIGNEDOUT" {
		*avatar = profileAvatar{}
		if loadSession(p.pin) == token {
			saveSession(p.pin, "")
		}
	}
	if state, ok := strings.CutPrefix(reply, "STATE "); ok {
		id, _, _ := strings.Cut(state, " ")
		return avatar.attach(ctx, p.localOwner(id), path, "STATE "+p.localOwner(state))
	}
	return reply
}
