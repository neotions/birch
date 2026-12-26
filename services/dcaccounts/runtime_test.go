package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
	"unicode/utf8"
)

const sampleFields = "7200 215 241 1 1 2 3 4 31 4 1 42 40 2 1 99"

func TestFeaturedMapOption(t *testing.T) {
	for _, mode := range []string{"olympus", "eden", "downtown", "basin", "fissure", "heavenfall", ""} {
		err := multiplayerCommand(context.Background(), []string{"server", "--config", filepath.Join(t.TempDir(), "missing.json"), "--featured", mode})
		valid := !persistentCharacters && (mode != "heavenfall" && mode != "")
		if err == nil || errors.Is(err, errServerConfig) != valid {
			t.Fatalf("unexpected launch option result for %q: %v", mode, err)
		}
	}
}

func TestRuntimeWire(t *testing.T) {
	p, ok := parseRuntime(sampleFields)
	if !ok || p.Ticks != 7200 || p.P99 != 241 || p.Confirm != 99 || p.Openings != 31 || p.Replayed != 1 || p.Cave != 2 {
		t.Fatal(p)
	}
	for _, bad := range []string{"", "123", sampleFields + " 0", "0 " + sampleFields, strings.Replace(sampleFields, " 31 ", " 32 ", 1), strings.Replace(sampleFields, " 1 2 ", " 4 2 ", 1), strings.Replace(sampleFields, " 4 1 ", " 5 1 ", 1), strings.Replace(sampleFields, " 99", " -1", 1)} {
		if _, ok := parseRuntime(bad); ok {
			t.Errorf("accepted %q", bad)
		}
	}
	r, err := startRecorder(runtimeConfig{}, t.TempDir())
	if r != nil || err != nil {
		t.Fatal("diagnostics must default to off")
	}
	if err := multiplayerCommand(context.Background(), []string{"server", "--headed", "--headless"}); err == nil || !strings.Contains(err.Error(), "either") {
		t.Fatal(err)
	}
}

func TestRuntimePrivatePipe(t *testing.T) {
	store := newTestProfiles(t)
	game := newCampaign(io.Discard, store)
	r, err := startRecorder(runtimeConfig{log: true, trace: true}, store.dir)
	if err != nil {
		t.Fatal(err)
	}
	game.runtime = r
	r.send("started", 0, nil)
	events := "ONLINE 3\nTICKET private-test-ticket\nRUNTIME malformed\n"
	var saves uint64
	if persistentCharacters {
		events += "SAVE " + discordTestUser + " 2 83.375 0 0 0 0\n"
		saves = 1
	}
	events += "RUNTIME " + sampleFields + "\nONLINE 0\nSTOPPED\n"
	err = game.readEvents(bufio.NewReader(strings.NewReader(events)))
	r.send("stopped", 0, nil)
	r.close()
	if err != io.EOF || !game.stopped.Load() || <-game.replies != "TICKET private-test-ticket" {
		t.Fatal(err)
	}
	if persistentCharacters {
		expectProfile(t, store, discordTestUser, profile{Class: 2, XP: 83.375})
	}
	for _, name := range []string{"server.log", "trace.jsonl"} {
		path := filepath.Join(store.dir, "runtime", name)
		data, err := os.ReadFile(path)
		if err != nil {
			t.Fatal(err)
		}
		for _, private := range []string{"private-test-ticket", discordTestUser, "83.375", "malformed", "TICKET", "SAVE"} {
			if bytes.Contains(data, []byte(private)) {
				t.Fatal("private pipe text leaked")
			}
		}
		h, err := runtimeTail(path)
		if err != nil || h.last.Event != "stopped" || h.last.Saves != saves || h.last.Dropped != 1 || len(h.samples) != 1 || h.samples[0].Openings != 31 || h.samples[0].Online != 3 || h.sparse != (name == "server.log") {
			t.Fatalf("%s: %+v %v", name, h, err)
		}
		if bytes.Count(data, []byte("\n")) != 5 {
			t.Fatal("expected start, join, sample, leave and stop")
		}
	}
}

func TestRuntimeStalledWriter(t *testing.T) {
	waiting, resume := make(chan struct{}), make(chan struct{})
	slow := newRuntimeSink(func(s runtimeSample) error {
		if s.Ticks == 1 {
			close(waiting)
			<-resume
		}
		return nil
	}, func() {})
	slow.offer(runtimeSample{Ticks: 1})
	<-waiting
	done := make(chan struct{})
	go func() {
		for i := 0; i < 100000; i++ {
			slow.offer(runtimeSample{})
		}
		close(done)
	}()
	select {
	case <-done:
		if slow.dropped.Load() != 100000-uint64(cap(slow.queue)) {
			t.Error("lost drop count")
		}
	case <-time.After(2 * time.Second):
		t.Error("publisher blocked on a stalled writer")
	}
	close(resume)
	<-done
	close(slow.queue)
	<-slow.done
}

func TestRuntimeLogCadence(t *testing.T) {
	r := runtimeRecorder{log: &runtimeSink{queue: make(chan runtimeSample, 16)}}
	var sample runtimeSample
	for i := 1; i <= 62; i++ {
		sample.Ticks = uint64(120 * i)
		if i == 2 {
			sample.Cave = 2
		}
		if i == 3 {
			sample.Openings = 1
		}
		if i == 4 {
			sample.Phase = 2
		}
		r.send("sample", 2, &sample)
	}
	if len(r.log.queue) != 4 {
		t.Fatal("unexpected log volume", len(r.log.queue))
	}
	sample.Ticks += 240
	r.send("sample", 2, &sample)
	if len(r.log.queue) != 5 {
		t.Fatal("missing heartbeat")
	}
}

func TestMonitorFileSafetyAndLegacyHeartbeat(t *testing.T) {
	file := filepath.Join(t.TempDir(), "server.log")
	var b bytes.Buffer
	if !errors.Is(runMonitor(context.Background(), []string{"--follow", file, "--once"}, &b), errNoSamples) {
		t.Fatal("unexpected empty input")
	}
	var buf strings.Builder
	buf.WriteString(strings.Repeat("private invite\n", 5000))
	for n := 1; n <= 65; n++ {
		fmt.Fprintf(&buf, "Campaign ticks=%d online=2 p95_us=192 p99_us=321 queue_age_ticks=1\r\n", 7200*n)
	}
	buf.WriteString("ONLINE 5\nprivate invite\nCampaign ticks=1 online=3 p95_us=100 p99_us=200 queue_age_ticks=98")
	if err := os.WriteFile(file, []byte(buf.String()), 0600); err != nil {
		t.Fatal(err)
	}
	if err := runMonitor(context.Background(), []string{"--follow", file, "--once"}, &b); err != nil {
		t.Fatal(err)
	}
	if !strings.Contains(b.String(), "0.321 ms") || !strings.Contains(b.String(), fmt.Sprintf("2 / %d online", monitorCapacity())) || strings.Contains(b.String(), "Knockwater") || strings.Contains(b.String(), "private") || strings.Contains(b.String(), "\x1b") {
		t.Fatal(b.String())
	}
	h, err := runtimeTail(file)
	if err != nil || len(h.samples) != historyLength || h.last.Ticks != 65*7200 {
		t.Fatal(err)
	}
	if st, _ := h.status(h.last.Time.Add(100 * time.Second)); st != "STALE" {
		t.Fatal(st)
	}
}

func TestMonitorTableAndHistory(t *testing.T) {
	now := time.Now().UTC()
	p, _ := parseRuntime(sampleFields)
	p.Event = "sample"
	p.Time = now
	p.Online = 3
	var h runtimeHistory
	h.add(p)
	data, _ := json.Marshal(p)
	if got, _, ok := decodeRecord(data, time.Time{}); !ok || got != p {
		t.Fatal("round trip", got)
	}
	if _, _, ok := decodeRecord(bytes.Replace(data, []byte("sample"), []byte("untrusted"), 1), now); ok {
		t.Fatal("unknown event accepted")
	}
	for _, w := range []int{32, 64, 65, 79, 100, 112} {
		d := dashboard{width: w, height: 24}
		lines := d.render(h, now)
		for _, line := range lines {
			if utf8.RuneCountInString(line) > w {
				t.Fatalf("overflow %d %q", w, line)
			}
		}
		table := strings.Join(lines, "\n")
		world := strings.Contains(table, "Defeated") && strings.Contains(table, "● Portal")
		if !persistentCharacters {
			world = strings.Contains(table, "Cinder Harbor") && !strings.Contains(table, "Portal")
		}
		if w >= 65 && (!world || !strings.Contains(table, "0.241 ms")) {
			t.Fatal(table)
		}
	}
	if st, _ := h.status(now.Add(5 * time.Second)); st != "STALE" {
		t.Fatal(st)
	}
	h.add(runtimeSample{Event: "started", Time: now})
	if len(h.samples) != 0 {
		t.Fatal("retained previous session")
	}
}

func BenchmarkRuntimePublish(b *testing.B) {
	// Exclude the asynchronous file encoders and the monitor process.
	r := runtimeRecorder{}
	for _, dst := range []**runtimeSink{&r.log, &r.trace, &r.view} {
		*dst = &runtimeSink{queue: make(chan runtimeSample, 16)}
	}
	b.ReportAllocs()
	for b.Loop() {
		v, _ := parseRuntime(sampleFields)
		r.send("sample", 3, &v)
		<-r.trace.queue
		<-r.view.queue
	}
}
