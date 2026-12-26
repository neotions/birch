package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"sync/atomic"
	"time"
)

type runtimeConfig struct{ headed, log, trace bool }

func (c runtimeConfig) active() bool { return c.headed || c.log || c.trace }

// Only counters and allowlisted labels leave the private protocol. Never format
// account pipe lines, session tickets, profile data, or player-supplied text.
type runtimeSample struct {
	Time      time.Time `json:"utc"`
	Event     string    `json:"event"`
	Online    int       `json:"online"`
	Ticks     uint64    `json:"ticks"`
	P95       uint64    `json:"p95_us"`
	P99       uint64    `json:"p99_us"`
	Queue     uint64    `json:"queue_age_ticks"`
	Brook     uint64    `json:"brook"`
	Cave      uint64    `json:"cave"`
	Hunt      uint64    `json:"hunt"`
	Attempt   uint64    `json:"attempt"`
	Openings  uint64    `json:"openings"`
	Phase     uint64    `json:"hart_phase"`
	Complete  uint64    `json:"complete"`
	Admitted  uint64    `json:"admitted"`
	Committed uint64    `json:"committed"`
	Rejected  uint64    `json:"rejected"`
	Replayed  uint64    `json:"replayed"`
	Confirm   uint64    `json:"confirm_p99_us"`
	Saves     uint64    `json:"saves"`
	Dropped   uint64    `json:"dropped"`

	Transport *transportRecord `json:"transport,omitempty"`
}

func parseRuntime(payload string) (runtimeSample, bool) {
	var s runtimeSample
	out := []*uint64{&s.Ticks, &s.P95, &s.P99, &s.Queue, &s.Brook, &s.Cave, &s.Hunt, &s.Attempt, &s.Openings, &s.Phase, &s.Complete, &s.Admitted, &s.Committed, &s.Rejected, &s.Replayed, &s.Confirm}
	if len(payload) > maxCampaignLine {
		return s, false
	}
	for i, field := range out {
		n, rest, more := strings.Cut(payload, " ")
		if more != (i < len(out)-1) {
			return runtimeSample{}, false
		}
		value, err := strconv.ParseUint(n, 10, 64)
		if err != nil {
			return runtimeSample{}, false
		}
		*field = value
		payload = rest
	}
	return s, s.valid()
}

func monitorCapacity() int {
	if persistentCharacters {
		return playerLimit
	}
	return dominationLimit
}

func (v runtimeSample) valid() bool {
	return v.Online >= 0 && v.Online <= monitorCapacity() && v.Brook <= playerLimit && v.Cave <= playerLimit && v.Brook+v.Cave <= playerLimit && v.Phase <= 4 && v.Openings <= 31 && v.Complete <= 1
}

type runtimeSink struct {
	queue   chan runtimeSample
	done    chan struct{}
	dropped atomic.Uint64
	failed  atomic.Bool
}

// Readers never wait on a terminal, disk, or the monitor child. Each sink
// has its own bounded queue. A stalled operator display cannot stall tracing.
func newRuntimeSink(write func(runtimeSample) error, finish func()) *runtimeSink {
	sink := &runtimeSink{queue: make(chan runtimeSample, 16), done: make(chan struct{})}
	go func() {
		defer close(sink.done)
		defer finish()
		for sample := range sink.queue {
			if err := write(sample); err != nil {
				sink.dropped.Add(1)
				sink.failed.Store(true)
				return
			}
		}
	}()
	return sink
}
func (s *runtimeSink) offer(p runtimeSample) {
	if s == nil {
		return
	}
	if s.failed.Load() {
		s.dropped.Add(1)
		return
	}
	select {
	case s.queue <- p:
	default:
		s.dropped.Add(1)
	}
}

type runtimeRecorder struct {
	log, trace, view *runtimeSink
	last             runtimeSample
	lastSummary      uint64
	saves            uint64
	skipped          uint64
	monitor          *exec.Cmd
}

// Called on the campaign reader only, or before startup/after drain.
func (r *runtimeRecorder) send(kind string, n int, values *runtimeSample) {
	if r == nil {
		return
	}
	previous := r.last
	if values != nil {
		r.last = *values
	}
	v := &r.last
	v.Time = time.Now().UTC()
	v.Event = kind
	v.Online = n
	v.Saves = r.saves
	v.Dropped = r.skipped
	for _, s := range []*runtimeSink{r.log, r.trace, r.view} {
		if s != nil {
			v.Dropped += s.dropped.Load()
		}
	}
	// The readable log records transitions and a minute heartbeat. Trace
	// records every aggregate, including a running count of rejected commands.
	if kind != "sample" || r.lastSummary == 0 || v.Ticks < r.lastSummary || v.Ticks-r.lastSummary >= 7200 ||
		previous.Hunt != v.Hunt || previous.Attempt != v.Attempt || previous.Openings != v.Openings ||
		previous.Phase != v.Phase || previous.Complete != v.Complete || previous.Brook != v.Brook || previous.Cave != v.Cave {
		r.log.offer(*v)
		if kind == "sample" {
			r.lastSummary = v.Ticks
		}
	}
	r.trace.offer(*v)
	r.view.offer(*v)
}

func (r *runtimeRecorder) close() {
	if r == nil {
		return
	}
	sinks := []*runtimeSink{r.view, r.log, r.trace}
	for _, s := range sinks {
		if s != nil {
			close(s.queue)
		}
	}
	timer := time.NewTimer(time.Second)
	defer timer.Stop()
	for _, s := range []*runtimeSink{r.log, r.trace, r.view} {
		if s == nil {
			continue
		}
		select {
		case <-s.done:
			if s.failed.Load() {
				fmt.Fprintln(os.Stderr, "A diagnostic output stopped. Check log space and monitor status.")
			}
		case <-timer.C:
			if r.monitor != nil {
				_ = r.monitor.Process.Kill()
			}
			fmt.Fprintln(os.Stderr, "Timed out draining diagnostics.")
			return
		}
	}
}

func (r *runtimeRecorder) attach() error {
	exe, err := os.Executable()
	if err != nil {
		return err
	}
	input, output, err := os.Pipe()
	if err != nil {
		return err
	}
	defer input.Close()
	cmd := exec.Command(exe, "monitor", "--stream")
	separateCampaign(cmd) // Drain the final sample and restore the terminal on EOF.
	cmd.Stdin = input
	cmd.Stdout = os.Stdout
	cmd.Stderr = os.Stderr
	if err = cmd.Start(); err != nil {
		output.Close()
		return err
	}
	r.monitor = cmd
	encoder := json.NewEncoder(output)
	r.view = newRuntimeSink(func(v runtimeSample) error { return encoder.Encode(v) }, func() { output.Close(); _ = cmd.Wait() })
	return nil
}

const runtimeLogFormat = "%s %s ticks=%d online=%d brook=%d cave=%d hunt=%d attempt=%d openings=%d hart=%d complete=%d p95_us=%d p99_us=%d queue_age_ticks=%d rejected=%d saves=%d dropped=%d"

func startRecorder(options runtimeConfig, root string) (*runtimeRecorder, error) {
	if !options.active() {
		return nil, nil
	}
	r := &runtimeRecorder{}
	dir := filepath.Join(root, "runtime")
	if options.log || options.trace {
		if err := os.MkdirAll(dir, 0700); err != nil {
			return nil, errors.New("Cannot create private server runtime folder.")
		}
		st, err := os.Lstat(dir)
		if err != nil || !st.IsDir() || st.Mode()&os.ModeSymlink != 0 {
			return nil, errors.New("Expected a private runtime directory.")
		}
	}
	if options.log {
		f, err := openRuntimeFile(filepath.Join(dir, "server.log"))
		if err != nil {
			return nil, errors.New("Cannot open private runtime/server.log.")
		}
		r.log = newRuntimeSink(func(v runtimeSample) error {
			if v.Transport != nil {
				_, err := fmt.Fprintf(f, "%s transport %s\n", v.Time.Format(time.RFC3339Nano), v.Transport)
				return err
			}
			_, err := fmt.Fprintf(f, runtimeLogFormat+"\n", v.Time.Format(time.RFC3339), v.Event, v.Ticks, v.Online, v.Brook, v.Cave, v.Hunt, v.Attempt, v.Openings, v.Phase, v.Complete, v.P95, v.P99, v.Queue, v.Rejected, v.Saves, v.Dropped)
			return err
		}, func() { _ = f.Close() })
	}
	if options.trace {
		f, err := openRuntimeFile(filepath.Join(dir, "trace.jsonl"))
		if err != nil {
			r.close()
			return nil, errors.New("Cannot open private runtime/trace.jsonl.")
		}
		enc := json.NewEncoder(f)
		r.trace = newRuntimeSink(func(v runtimeSample) error {
			if v.Transport != nil {
				// This is not a heartbeat. Don't imply that the host has zero players.
				return enc.Encode(struct {
					Time      time.Time        `json:"utc"`
					Event     string           `json:"event"`
					Transport *transportRecord `json:"transport"`
				}{v.Time, v.Event, v.Transport})
			}
			return enc.Encode(v)
		}, func() { _ = f.Close() })
	}
	if options.headed {
		if err := r.attach(); err != nil {
			r.close()
			return nil, errors.New("Could not start the server monitor. Try --headless.")
		}
	}
	return r, nil
}
