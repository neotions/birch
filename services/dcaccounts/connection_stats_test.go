//go:build bittitan

package main

import (
	"birch.local/dcaccounts/internal/matchmaking"
	"bufio"
	"bytes"
	"context"
	"crypto/ed25519"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"testing"
	"time"
)

// Match dominationProtocol in games/bittitan/basin.cpp.
const dominationProtocol = 0x42547c

func TestTwoRoomsShareTLS(t *testing.T) {
	exe := os.Getenv("BITTITAN_TEST_NATIVE_HOST")
	if exe == "" {
		t.Skip("Set BITTITAN_TEST_NATIVE_HOST to the Release host")
	}
	_, key, err := ed25519.GenerateKey(nil)
	if err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithTimeout(t.Context(), 10*time.Second)
	defer cancel()
	cfg := hostConfig{profileDir: t.TempDir(), serverKey: key, discordOnly: true}
	room, closeRoom, err := startCompetitive(ctx, exe, cfg, party{key: "server"}, nil, "--domination")
	if err != nil {
		t.Fatal(err)
	}
	defer closeRoom()
	eden, closeEden, err := startCompetitive(ctx, exe, cfg, party{key: "server"}, nil, "--featured")
	if err != nil {
		t.Fatal(err)
	}
	defer closeEden()
	rooms := &matchmaking.Directory[*accountHost]{}
	rooms.Set(matchmaking.Domination, room)
	rooms.Set(matchmaking.Featured, eden)
	h := &accountHost{config: cfg, rooms: rooms}
	p := startParty(t, h)
	settings := serverConfig{Address: p.address.String(), ClientID: defaultDiscordID, Fingerprint: rawURL.EncodeToString(p.pin[:])}
	for _, status := range []string{"status", "domination-status", "featured-status", "eden-status"} {
		want := "ONLINE " + settings.Address + " 0 32"
		if status == "eden-status" || status == "featured-status" {
			want += " olympus"
		}
		if got := queryStatusFor(ctx, settings, t.TempDir(), gameVersion, status); got != want {
			t.Fatalf("status %s, wanted %s", got, want)
		}
	}
	// Emulate the verified account handoff. Grants must be bound to one world.
	for prefix, selected := range map[string]*accountHost{"DOM": room, "EDEN": eden} {
		ticket, err := selected.issue(discordTestUser, "Pilot")
		if err != nil {
			t.Fatal(err)
		}
		token, err := strconv.ParseUint(ticket, 16, 64)
		if err != nil {
			t.Fatal(err)
		}
		grant := selected.access.issue()
		if grant == "" || h.access.acquire(grant) != nil || selected != room && room.access.acquire(grant) != nil || selected != eden && eden.access.acquire(grant) != nil {
			t.Fatal("incorrect grant routing")
		}
		c, err := p.dial(ctx)
		if err != nil {
			t.Fatal(err)
		}
		defer c.Close()
		c.SetDeadline(time.Now().Add(3 * time.Second))
		fmt.Fprintf(c, "%s PLAY %s\n", prefix, grant)
		le := binary.LittleEndian
		hello := le.AppendUint64([]byte{6, 0xb1, 1, 0, 10, 0, 11, 0}, token)
		if _, err = c.Write(append(hello, 1, 0, 'X')); err != nil {
			t.Fatal(err)
		}
		for _, kind := range []byte{12, 16} {
			head := make([]byte, 8)
			if _, err = io.ReadFull(c, head); err != nil || head[4] != kind {
				t.Fatalf("missing game frame %d: %v", kind, err)
			}
			body := make([]byte, le.Uint16(head[6:]))
			if _, err = io.ReadFull(c, body); err != nil {
				t.Fatal(err)
			}
			// Snapshot revision, visit ID and public payload length precede the mode.
			if kind == 16 && (len(body) < 30 || le.Uint32(body[26:]) != dominationProtocol) {
				t.Fatal("wrong Domination snapshot protocol")
			}
		}
	}
}

func TestRelayFirstEnd(t *testing.T) {
	for _, clientEnds := range []bool{true, false} {
		client, front := net.Pipe()
		back, host := net.Pipe()
		defer client.Close()
		defer host.Close()
		client.SetDeadline(time.Now().Add(3 * time.Second))
		host.SetDeadline(time.Now().Add(3 * time.Second))
		done := make(chan transportRecord, 1)
		go func() {
			var stats relayStats
			relay(front, front, back, "host-relay", 0, &stats)
			done <- stats.record
		}()
		send := func(from, to net.Conn, body string) {
			go io.WriteString(from, body)
			data := make([]byte, len(body))
			if _, err := io.ReadFull(to, data); err != nil || string(data) != body {
				t.Fatal("relay corrupted data", err)
			}
		}
		send(client, host, "input")
		send(host, client, "snapshot")
		want := "host_read"
		if clientEnds {
			client.Close()
			want = "client_read"
		} else {
			host.Close()
		}
		select {
		case v := <-done:
			if v.First != want || v.Reason != "eof" || v.FromClient != 5 || v.ToClient != 8 {
				t.Fatalf("wrong first close or totals: %v", v)
			}
		case <-time.After(3 * time.Second):
			t.Fatal("relay did not stop")
		}
	}
}

func TestRelayErrorAttribution(t *testing.T) {
	for _, tc := range []struct {
		outbound, write bool
		err             error
		first, reason   string
	}{
		{false, true, &net.OpError{Op: "write", Err: syscall.Errno(10054)}, "client_write", "reset"},
		{true, false, os.ErrDeadlineExceeded, "client_read", "timeout"},
		{true, true, net.ErrClosed, "host_write", "closed"},
		{false, false, errors.New("sensitive address"), "host_read", "io"},
	} {
		var s relayStats
		s.begin(nil, nil)
		s.toClient.failed, s.toHost.failed = tc.write, tc.write
		s.finish(tc.outbound, tc.err, s.start.Add(2*time.Second))
		v := s.record
		if v.First != tc.first || v.Reason != tc.reason || v.InputAge != 2000 || v.OutputAge != 2000 || strings.Contains(v.String(), "sensitive") {
			t.Fatal(v)
		}
	}
}

func TestBitTitanConnectionRecords(t *testing.T) {
	store := newTestProfiles(t)
	r, err := startRecorder(runtimeConfig{log: true, trace: true}, store.dir)
	if err != nil {
		t.Fatal(err)
	}
	game := newCampaign(io.Discard, store)
	game.runtime = r
	events := "RUNTIME peer 12 admitted 0 2 0 0 0 0\nONLINE 1\nRUNTIME peer 12 bad_secret 0 4 1 33 0 0\nRUNTIME peer 12 protocol 0 4 1 33 100 2\nONLINE 0\n"
	if err := game.readEvents(bufio.NewReader(strings.NewReader(events))); !errors.Is(err, io.EOF) {
		t.Fatal(err)
	}
	r.transport(transportRecord{Number: 12, First: "host_read", Reason: "eof"})
	r.close()
	for _, file := range []string{"server.log", "trace.jsonl"} {
		path := filepath.Join(store.dir, "runtime", file)
		data, err := os.ReadFile(path)
		if err != nil || bytes.Contains(data, []byte("bad_secret")) || !bytes.Contains(data, []byte("protocol")) || !bytes.Contains(data, []byte("host_read")) {
			t.Fatalf("bad diagnostic output for %s", file)
		}
		h, err := runtimeTail(path)
		if err != nil || h.last.Event != "leave" || h.last.Dropped != 1 {
			t.Fatal("diagnostics changed monitor state", err)
		}
	}
}

func TestHostRelayMarksUnmodifiedClients(t *testing.T) {
	listener, err := net.Listen("tcp4", loopback+":0")
	if err != nil {
		t.Fatal(err)
	}
	defer listener.Close()
	trace := &runtimeSink{queue: make(chan runtimeSample, 4)}
	h := &accountHost{gameAddr: listener.Addr().String(), recorder: &runtimeRecorder{trace: trace}}
	p := startParty(t, h)
	c, err := p.dial(t.Context())
	if err != nil {
		t.Fatal(err)
	}
	defer c.Close()
	c.SetDeadline(time.Now().Add(3 * time.Second))
	if _, err = fmt.Fprintf(c, "PLAY %s\nprivate-game-data", p.key); err != nil {
		t.Fatal(err)
	}
	listener.(*net.TCPListener).SetDeadline(time.Now().Add(3 * time.Second))
	game, err := listener.Accept()
	if err != nil {
		t.Fatal(err)
	}
	defer game.Close()
	game.SetDeadline(time.Now().Add(3 * time.Second))
	reader := bufio.NewReader(game)
	if connectionNumber(reader) != 1 {
		t.Fatal("missing private correlation frame")
	}
	reader.Discard(16)
	body := make([]byte, len("private-game-data"))
	if _, err = io.ReadFull(reader, body); err != nil || string(body) != "private-game-data" {
		t.Fatal("lost buffered client bytes")
	}
	game.Close()
	select {
	case sample := <-trace.queue:
		v := sample.Transport
		if v == nil || v.Number != 1 || v.First != "host_read" || v.Reason != "eof" || v.FromClient != int64(len(body)) {
			t.Fatal(v)
		}
	case <-time.After(3 * time.Second):
		t.Fatal("no host relay record")
	}
}

// Opt-in Windows fixture. Exercise the actual private pipe and public TLS
// relay with a synthetic account and a legacy client that sends no diagnostics.
func TestBitTitanNativeMatchDisconnect(t *testing.T) {
	exe := os.Getenv("BITTITAN_TEST_NATIVE_HOST")
	if exe == "" {
		t.Skip("Set BITTITAN_TEST_NATIVE_HOST to the absolute path of bittitan_host.exe")
	}
	ctx, cancel := context.WithTimeout(t.Context(), 15*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, exe, "--account-pipe", "--featured", "olympus", "--runtime-stats")
	cmd.Dir = t.TempDir()
	in, err := cmd.StdinPipe()
	if err != nil {
		t.Fatal(err)
	}
	defer in.Close()
	out, err := cmd.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	if err = cmd.Start(); err != nil {
		t.Fatal(err)
	}
	defer func() { cancel(); cmd.Wait() }()
	reader := bufio.NewReader(out)
	line, err := readLine(reader)
	port, ok := strings.CutPrefix(line, "READY ")
	if err != nil || !ok {
		t.Fatal("private host startup failed")
	}
	game := newCampaign(in, newTestProfiles(t))
	records := make(chan runtimeSample, 32)
	game.runtime = &runtimeRecorder{trace: &runtimeSink{queue: records}}
	go game.readEvents(reader)
	h := &accountHost{gameAddr: net.JoinHostPort(loopback, port), recorder: game.runtime}
	p := startParty(t, h)
	ticket, err := game.issue(discordTestUser, "Fixture")
	if err != nil {
		t.Fatal(err)
	}
	token, err := strconv.ParseUint(ticket, 16, 64)
	if err != nil {
		t.Fatal(err)
	}
	c, err := p.dial(ctx)
	if err != nil {
		t.Fatal(err)
	}
	defer c.Close()
	c.SetDeadline(time.Now().Add(5 * time.Second))
	fmt.Fprintf(c, "PLAY %s\n", p.key)
	le := binary.LittleEndian
	send := func(kind byte, body []byte) {
		frame := le.AppendUint16([]byte{6, 0xb1, 1, 0, kind, 0}, uint16(len(body)))
		if _, err := c.Write(append(frame, body...)); err != nil {
			t.Fatal(err)
		}
	}
	receive := func() (byte, []byte) {
		header := make([]byte, 8)
		if _, err := io.ReadFull(c, header); err != nil {
			t.Fatal(err)
		}
		body := make([]byte, le.Uint16(header[6:]))
		if _, err := io.ReadFull(c, body); err != nil {
			t.Fatal(err)
		}
		return header[4], body
	}
	send(10, append(le.AppendUint64(nil, token), 1, 0, 'X'))
	kind, grant := receive()
	if kind != 12 || len(grant) < 40 {
		t.Fatal("missing control grant")
	}
	// Use the current round and controlled pilot from the first match snapshot.
	kind, snap := receive()
	if kind != 16 || len(snap) < 58 || le.Uint32(snap[26:]) != dominationProtocol {
		t.Fatal("missing Domination snapshot")
	}
	private := 26 + int(le.Uint16(snap[24:]))
	if private+2 > len(snap) || private+2+int(le.Uint16(snap[private:])) != len(snap) {
		t.Fatal("bad private snapshot length")
	}
	// Olympus has no drone overflow and the four transport slots are idle.
	const heroBytes = 6 + 8 + 16 + 78 // timers, pilot masks, burns and viewer-specific scans
	if len(snap) < private+6+heroBytes {
		t.Fatal("missing transport slots")
	}
	own := snap[private+6+heroBytes:]
	// Skip the variable-length fields and projectiles, then the input acknowledgement.
	if len(own) < 4 {
		t.Fatal("missing fields")
	}
	shots := 4 + 13*int(le.Uint32(own))
	if shots+4 > len(own) {
		t.Fatal("missing projectile count")
	}
	entity := shots + 4 + 24*int(le.Uint32(own[shots:])) + 4
	if entity+8 > len(own) {
		t.Fatal("missing controlled entity")
	}
	input := le.AppendUint32(grant[16:40:40], 1)
	input = le.AppendUint16(input, 64)
	for _, word := range []uint32{dominationProtocol, 0, 0, 0, 0, 0, 0, 0, 0} {
		input = le.AppendUint32(input, word)
	}
	input = append(input, own[entity:entity+8]...)
	input = append(input, make([]byte, 8)...) // No strike target.
	input = le.AppendUint32(input, 0)         // No loadout change.
	input = le.AppendUint32(input, le.Uint32(snap[50:]))
	input = le.AppendUint32(input, le.Uint32(snap[54:])&7)
	send(17, input)
	for i := 0; i < 6; i++ {
		if kind, _ := receive(); kind != 16 {
			t.Fatal("expected match snapshot")
		}
	}
	c.Close()
	var native, relayClosed bool
	for !native || !relayClosed {
		select {
		case event := <-records:
			v := event.Transport
			if v == nil {
				continue
			}
			t.Log(v)
			if v.Number != 1 {
				t.Fatal("mismatched connection")
			}
			if v.First == "native" && (v.Reason == "eof" || v.Reason == "read_error") {
				native = v.Deployment == 5 && v.Flying == 0 && v.Sequence == 1 && v.Drops == 0
				if !native {
					t.Fatal("lost authoritative pilot state")
				}
			} else if v.First == "client_read" && v.Reason == "eof" {
				relayClosed = true
			}
		case <-ctx.Done():
			t.Fatal("missing native or relay disconnect record")
		}
	}

	// A malformed frame must close from the native side. The second
	// connection cannot inherit the previous pilot's deployment or inputs.
	bad, err := p.dial(ctx)
	if err != nil {
		t.Fatal(err)
	}
	defer bad.Close()
	bad.SetDeadline(time.Now().Add(3 * time.Second))
	if _, err := fmt.Fprintf(bad, "PLAY %s\nBADFRAME", p.key); err != nil {
		t.Fatal(err)
	}
	native, relayClosed = false, false
	for !native || !relayClosed {
		select {
		case sample := <-records:
			v := sample.Transport
			if v == nil || v.Number != 2 {
				continue
			}
			t.Log(v)
			if v.First == "native" {
				native = v.Reason == "protocol" && v.Deployment == 0 && v.Sequence == 0
			} else {
				relayClosed = v.First == "host_read"
			}
		case <-ctx.Done():
			t.Fatal("missing host protocol rejection")
		}
	}
}
