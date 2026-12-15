package main

import (
	"bytes"
	"encoding/json"
	"io"
	"net"
	"strings"
	"testing"
	"time"
)

func TestPresenceRequiresGamePIDAndBoundedLabels(t *testing.T) {
	for _, line := range []string{
		"22\tPlay\tSolo\t0", "42\t\tSolo\t0", "42\tPlay\tSolo\t6",
		"42\tPlay\tSolo\t-1", "42\tPlay\tSolo\t1\textra", "42\tPlay\tSolo\n\t1",
		"42\tPlay\t" + strings.Repeat("b", 101) + "\t1", "42\tPlay\x7f\tSolo\t1",
	} {
		if _, ok := parseActivity(line, 42); ok {
			t.Fatalf("unexpected activity from %q", line)
		}
	}
	for _, b := range [][]byte{
		{1, 0, 0, 0, 1, 0, 1, 0},      // over 64 KiB, before reading a body
		{1, 0, 0, 0, 2, 0, 0, 0, '{'}, // truncated
		{11, 0, 0, 0, 0, 0, 0, 0},
	} {
		if _, err := readRPC(bytes.NewReader(b)); err == nil {
			t.Fatal("accepted corrupt RPC frame")
		}
	}
}

func waitActivity(t *testing.T, pipe net.Conn, details, state string, size float64) float64 {
	t.Helper()
	packet, err := readRPC(pipe)
	if err != nil || packet.op != rpcFrame {
		t.Fatalf("missing activity: %v", err)
	}
	var frame struct {
		Cmd, Nonce string
		Args       struct {
			PID      int
			Activity map[string]any
		}
	}
	if json.Unmarshal(packet.body, &frame) != nil || frame.Cmd != "SET_ACTIVITY" || frame.Nonce == "" || frame.Args.PID != 42 {
		t.Fatalf("unexpected frame: %s", packet.body)
	}
	a := frame.Args.Activity
	if details == "" {
		if a != nil || !bytes.Contains(packet.body, []byte("\"activity\":null")) {
			t.Fatalf("expected clear, got %s", packet.body)
		}
		return 0
	}
	const page = "https://neotions.itch.io/dangerous-cavern"
	if a["details"] != details || a["state"] != state || a["details_url"] != page ||
		a["buttons"].([]any)[0].(map[string]any)["url"] != page || a["secrets"] != nil ||
		bytes.Contains(packet.body, []byte("private")) {
		t.Fatalf("bad activity: %s", packet.body)
	}
	if size > 0 {
		counts := a["party"].(map[string]any)["size"].([]any)
		if counts[0] != size || counts[1] != float64(playerLimit) {
			t.Fatalf("bad party: %v", counts)
		}
	} else if a["party"] != nil {
		t.Fatal("a solo player has a party")
	}
	return a["timestamps"].(map[string]any)["start"].(float64)
}

func readyDiscord(t *testing.T, pipe net.Conn) {
	t.Helper()
	pipe.SetDeadline(time.Now().Add(3 * time.Second))
	packet, err := readRPC(pipe)
	var hello map[string]any
	if err != nil || packet.op != rpcHandshake || json.Unmarshal(packet.body, &hello) != nil ||
		len(hello) != 2 || hello["v"] != float64(1) || hello["client_id"] != defaultDiscordID {
		t.Fatalf("invalid hello: %v %s", err, packet.body)
	}
	if err := sendRPC(pipe, rpcFrame, []byte("{\"evt\":\"READY\",\"data\":{\"user\":{\"id\":\"private\"}}}")); err != nil {
		t.Fatal(err)
	}
}

func TestSoloPreviewFollowsDesktopUserAndDisconnect(t *testing.T) {
	for _, name := range []string{"neotions", "visitor", ""} {
		client, peer := net.Pipe()
		access := make(chan bool, 3)
		current := activity{"Birch Brook", "Solo", 0}
		go discordSession(t.Context(), client, nil, &current, 42, 123, time.Second, func(v bool) {
			access <- v
		})
		peer.SetDeadline(time.Now().Add(3 * time.Second))
		if _, err := readRPC(peer); err != nil {
			t.Fatal(err)
		}
		body, _ := json.Marshal(map[string]any{"evt": "READY", "data": map[string]any{
			"user": map[string]string{"username": name, "global_name": "neotions"},
		}})
		if err := sendRPC(peer, rpcFrame, body); err != nil {
			t.Fatal(err)
		}
		waitActivity(t, peer, "Birch Brook", "Solo", 0)
		peer.Close()
		if <-access != (name == "neotions") {
			t.Fatal("unexpected solo access")
		}
		select {
		case enabled := <-access:
			if enabled {
				t.Fatal("preview survived disconnect")
			}
		case <-time.After(3 * time.Second):
			t.Fatal("desktop disconnect was not observed")
		}
	}
}

func TestPresenceRetryActivityCoalescingReconnectionAndClear(t *testing.T) {
	// These in-memory pipes are isolated from the real Discord desktop app.
	game, input := io.Pipe()
	defer input.Close()
	defer game.Close()
	first, peer := net.Pipe()
	second, next := net.Pipe()
	defer peer.Close()
	defer next.Close()
	done := make(chan struct{})
	go func() {
		defer close(done)
		attempt := 0
		shareActivity(t.Context(), game, 42, func() presencePipe {
			attempt++
			switch attempt {
			case 2:
				return first
			case 3:
				return second
			}
			return nil
		}, 5*time.Millisecond, 100*time.Millisecond, func(bool) {})
	}()

	io.WriteString(input, "42\tBirch Brook\tSolo\t0\n")
	readyDiscord(t, peer)
	start := waitActivity(t, peer, "Birch Brook", "Solo", 0)
	if start <= 0 {
		t.Fatal("missing start time")
	}
	io.WriteString(input, "42\tPause\tSolo\t0\n42\tKnockwater Cave\tMage\t5\n")
	if err := sendRPC(peer, rpcPing, []byte("ping")); err != nil {
		t.Fatal(err)
	}
	if response, err := readRPC(peer); err != nil || response.op != rpcPong || string(response.body) != "ping" {
		t.Fatal("ping not answered during cooldown")
	}
	if waitActivity(t, peer, "Knockwater Cave", "Mage", 5) != start {
		t.Fatal("elapsed time reset")
	}
	sendRPC(peer, rpcClose, nil)
	readyDiscord(t, next)
	if waitActivity(t, next, "Knockwater Cave", "Mage", 5) != start {
		t.Fatal("lost elapsed time on reconnect")
	}
	input.Close()
	waitActivity(t, next, "", "", 0)
	select {
	case <-done:
	case <-time.After(time.Second):
		t.Fatal("helper did not exit after stdin closed")
	}
}
