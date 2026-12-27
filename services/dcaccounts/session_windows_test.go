//go:build windows && bittitan

package main

import (
	"bytes"
	"crypto/tls"
	"net"
	"os"
	"strings"
	"testing"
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
	room := &accountHost{identities: s, config: hostConfig{serverKey: []byte{1}}, party: endpoint}
	h := &accountHost{domination: room}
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
	token, err := s.issueSession(id)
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
	round, ok := strings.CutPrefix(command("ROUND"), "ROUND ")
	if !ok {
		t.Fatal("no AI session")
	}
	for range 2 {
		got := command("AI " + round + " 1 0 1")
		if !strings.HasPrefix(got, "STATE "+endpoint.localOwner(id)+" Flight_1 25 25 25 ") {
			t.Fatal(got)
		}
	}
	if command("LOGOUT") != "SIGNEDOUT" || loadSessionRecord(pin) != "" || avatar.owner != "" {
		t.Fatal("logout")
	}
}
