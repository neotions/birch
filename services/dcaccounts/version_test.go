package main

import (
	"bufio"
	"crypto/ed25519"
	"fmt"
	"io"
	"strings"
	"testing"
	"time"
)

func TestVersionGateBeforeOAuthAndCapacity(t *testing.T) {
	_, key, err := ed25519.GenerateKey(nil)
	if err != nil {
		t.Fatal(err)
	}
	h := &accountHost{config: hostConfig{serverKey: key, discordOnly: true}, online: func() int32 { return playerLimit }}
	p := startParty(t, h)
	cfg := serverConfig{Address: p.address.String(), ClientID: defaultDiscordID, Fingerprint: rawURL.EncodeToString(p.pin[:])}
	dir := t.TempDir()
	for _, client := range []string{"", gameVersion, "0.0.0.1"} {
		want := "ONLINE " + cfg.Address + " 5 5"
		if client == "0.0.0.1" {
			want = "MISMATCH " + cfg.Address + " " + gameVersion
		}
		if got := queryStatusFor(t.Context(), cfg, dir, client, "status"); got != want {
			t.Errorf("status for %q = %q, want %q", client, got, want)
		}
	}
	for _, op := range []string{"discord", "discord@0.0.0.1", "discord@" + gameVersion} {
		conn, err := p.dial(t.Context())
		if err != nil {
			t.Fatal(err)
		}
		conn.SetDeadline(time.Now().Add(3 * time.Second))
		fmt.Fprintln(conn, op, "server Player")
		got, err := readLine(bufio.NewReaderSize(conn, maxLine))
		conn.Close()
		want := "VERSION " + gameVersion
		if op == "discord@"+gameVersion {
			want = "FULL"
		}
		if err != nil || got != want {
			t.Errorf("admission for %q = %q, %v, want %q", op, got, err, want)
		}
	}
}

func TestVersionMismatchBetweenGameAndHelperNeverDials(t *testing.T) {
	for _, op := range []string{"discord", "discord@0.0.0.1"} {
		err := runJoin(t.Context(), strings.NewReader(op+" server Player\n"), io.Discard)
		if err == nil || !strings.Contains(err.Error(), "itch.io") {
			t.Fatalf("unexpected helper mismatch: %v", err)
		}
	}
}
