package main

import (
	"bufio"
	"context"
	"encoding/json"
	"fmt"
	"net/netip"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func menuFeedback(t *testing.T, p party, input string) string {
	t.Helper()
	return runFeedback(t.Context(), strings.NewReader(input), func(ctx context.Context) (party, error) {
		if _, ok := ctx.Deadline(); !ok {
			t.Fatal("feedback resolution must have a deadline")
		}
		return p, nil
	})
}

func TestFeedbackWhenFullUsesPinnedServerAndPrivateInbox(t *testing.T) {
	dir, _, cfg := newTestServerConfig(t)
	key, err := cfg.hostKey(dir)
	if err != nil {
		t.Fatal(err)
	}
	h := &accountHost{
		online: func() int32 { return playerLimit },
		config: hostConfig{serverKey: key, profileDir: dir, discordOnly: true},
	}
	p := startParty(t, h)
	wrong := p
	wrong.pin[0] ^= 1
	if got := menuFeedback(t, wrong, "bug\nwrong server\n"); got != "OFFLINE" {
		t.Fatal(got)
	}
	guest := startParty(t, &accountHost{config: hostConfig{profileDir: dir}, online: func() int32 { return 0 }})
	if got := menuFeedback(t, guest, "suggestion\ninvite only\n"); got != "UNAVAILABLE" {
		t.Fatal(got)
	}
	if _, err := os.Stat(filepath.Join(dir, "feedback")); !os.IsNotExist(err) {
		t.Fatal("invite or unpinned host accepted feedback")
	}
	long := strings.Repeat("é", feedbackTextBytes/2)
	for _, input := range []string{"bug\nMy rod said \"snagged\" twice.\n", "suggestion\nMore fish 🐟\n", "bug\n" + long + "\n"} {
		if got := menuFeedback(t, p, input); got != "SENT" {
			t.Fatal(got)
		}
	}
	if got := menuFeedback(t, p, "bug\nfourth\n"); got != "LIMIT" {
		t.Fatal(got)
	}
	data, err := os.ReadFile(filepath.Join(dir, "feedback", "inbox.jsonl"))
	if err != nil {
		t.Fatal(err)
	}
	lines := strings.Split(string(data), "\n")
	if len(lines) != 4 || lines[3] != "" {
		t.Fatal("expected three single-line records")
	}
	for i, want := range []string{"My rod said \"snagged\" twice.", "More fish 🐟", long} {
		var r feedbackRecord
		decoder := json.NewDecoder(strings.NewReader(lines[i]))
		decoder.DisallowUnknownFields()
		if decoder.Decode(&r) != nil || r.UTC.IsZero() || r.UTC.Location() != time.UTC ||
			r.Version != gameVersion || r.Text != want || r.Kind != []string{"bug", "suggestion", "bug"}[i] {
			t.Fatal("unexpected or identifying data in feedback")
		}
	}
	if _, err := p.requestTicket(t.Context(), "discord", "Test", nil); err == nil || !strings.Contains(err.Error(), "full") {
		t.Fatal("feedback changed capacity")
	}
}

func TestFeedbackRejectsMalformedInputBeforeConnecting(t *testing.T) {
	for _, input := range []string{
		"", "bug\n", "bug\nno newline", "unknown\nhello\n", "suggestion\n \n", "bug\n\u200b\n",
		"bug\nbad\x00text\n", "bug\nbad\xfftext\n", "bug\nbad\ttext\n", "bug\nbad\u2028text\n",
		"bug\ntext\nextra\n", "bug\n" + strings.Repeat("é", 401) + "\n",
	} {
		got := runFeedback(t.Context(), strings.NewReader(input), func(context.Context) (party, error) {
			t.Fatal("invalid input reached the network")
			return party{}, nil
		})
		if got != "INVALID" {
			t.Fatalf("invalid input returned %s", got)
		}
	}
}

func TestFeedbackServerRejectsMalformedRequestsAndUnavailableStorage(t *testing.T) {
	dir, _, cfg := newTestServerConfig(t)
	key, err := cfg.hostKey(dir)
	if err != nil {
		t.Fatal(err)
	}
	p := startParty(t, &accountHost{online: func() int32 { return 0 }, config: hostConfig{serverKey: key, profileDir: dir}})
	for _, body := range []string{"junk bug text", "0.4.6.1 other text", "1.2.3 bug \t", "1.2.3 suggestion " + strings.Repeat("x", 801)} {
		conn, err := p.dial(t.Context())
		if err != nil {
			t.Fatal(err)
		}
		conn.SetDeadline(time.Now().Add(3 * time.Second))
		fmt.Fprintln(conn, "FEEDBACK", body)
		reply, err := readLine(bufio.NewReader(conn))
		conn.Close()
		if err != nil || reply != "INVALID" {
			t.Fatal("server failed to validate a raw request")
		}
	}
	path := filepath.Join(dir, "feedback")
	if err := os.Mkdir(path, 0700); err != nil {
		t.Fatal(err)
	}
	file := filepath.Join(path, "inbox.jsonl")
	if err := os.WriteFile(file, []byte("torn"), 0600); err != nil {
		t.Fatal(err)
	}
	if got := menuFeedback(t, p, "bug\nOne\n"); got != "UNAVAILABLE" {
		t.Fatal(got)
	}
	if data, err := os.ReadFile(file); err != nil || string(data) != "torn" {
		t.Fatal("damaged inbox modified")
	}
	if err := os.Truncate(file, feedbackInboxBytes-1); err != nil {
		t.Fatal(err)
	}
	full, err := os.OpenFile(file, os.O_WRONLY|os.O_APPEND, 0600)
	if err != nil {
		t.Fatal(err)
	}
	_, err = full.WriteString("\n")
	if closeErr := full.Close(); closeErr != nil {
		t.Fatal(closeErr)
	}
	if err != nil {
		t.Fatal(err)
	}
	if got := menuFeedback(t, p, "bug\nTwo\n"); got != "UNAVAILABLE" {
		t.Fatal(got)
	}
	if info, err := os.Stat(file); err != nil || info.Size() != feedbackInboxBytes {
		t.Fatal("inbox exceeded cap")
	}
}

func TestConcurrentFeedbackReceiptsMatchStoredMessages(t *testing.T) {
	dir := t.TempDir()
	var inbox feedbackInbox
	results := make(chan string, 2*feedbackPerPeer)
	for i := range cap(results) {
		go func() {
			results <- inbox.submit(dir, netip.MustParseAddr("192.0.2.7"), fmt.Sprintf("0.4.6.1 bug report %d", i))
		}()
	}
	sent := 0
	for range cap(results) {
		switch <-results {
		case "SENT":
			sent++
		case "LIMIT":
		default:
			t.Error("unexpected feedback response")
		}
	}
	data, err := os.ReadFile(filepath.Join(dir, "feedback", "inbox.jsonl"))
	if err != nil || sent != feedbackPerPeer || strings.Count(string(data), "\n") != sent {
		t.Fatal("concurrent receipts disagree with the inbox")
	}
}

func TestFeedbackRateLimitsExpire(t *testing.T) {
	var inbox feedbackInbox
	now := time.Now()
	peer := netip.MustParseAddr("192.0.2.1")
	for range feedbackPerMinute {
		if !inbox.allow(peer, now) {
			t.Fatal("unexpected early refusal")
		}
		peer = peer.Next()
	}
	if inbox.allow(peer, now.Add(59*time.Second)) || !inbox.allow(peer, now.Add(time.Minute)) {
		t.Fatal("global rate limit")
	}
	for range feedbackPerPeer - 1 {
		if !inbox.allow(peer, now.Add(time.Minute)) {
			t.Fatal("unexpected per-peer refusal")
		}
	}
	if inbox.allow(peer, now.Add(119*time.Second)) || !inbox.allow(peer, now.Add(120*time.Second)) {
		t.Fatal("peer rate limit")
	}
}
