package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"time"
)

const historyLength = 60

// Both the foreground view and the read-only follower live outside the
// account service. No login or connection to the game socket is necessary.
type runtimeHistory struct {
	last    runtimeSample
	samples []runtimeSample
	sparse  bool
}

func (h *runtimeHistory) add(s runtimeSample) {
	if s.Event == "started" || s.Ticks < h.last.Ticks {
		h.samples = nil
	}
	h.last = s
	if s.Event != "sample" && s.Event != "legacy" {
		return
	}
	if len(h.samples) == historyLength {
		h.samples = h.samples[1:]
	}
	h.samples = append(h.samples, s)
}

func decodeRecord(line []byte, modified time.Time) (runtimeSample, bool, bool) {
	var v runtimeSample
	if len(line) == 0 || len(line) > 2048 {
		return v, false, false
	}
	sparse := false
	switch line[0] {
	case '{':
		if json.Unmarshal(line, &v) != nil {
			return v, false, false
		}
	case 'C':
		// Existing 0.4.8.1 stdout. Never echo other lines from an old log.
		n, err := fmt.Sscanf(string(line), "Campaign ticks=%d online=%d p95_us=%d p99_us=%d queue_age_ticks=%d", &v.Ticks, &v.Online, &v.P95, &v.P99, &v.Queue)
		if err != nil || n != 5 {
			return v, false, false
		}
		v.Time = modified.UTC()
		v.Event = "legacy"
		return v, true, v.Online >= 0 && v.Online <= monitorCapacity()
	default:
		var stamp string
		n, err := fmt.Sscanf(string(line), runtimeLogFormat, &stamp, &v.Event, &v.Ticks, &v.Online, &v.Brook, &v.Cave, &v.Hunt, &v.Attempt, &v.Openings, &v.Phase, &v.Complete, &v.P95, &v.P99, &v.Queue, &v.Rejected, &v.Saves, &v.Dropped)
		if err != nil || n != 17 {
			return v, false, false
		}
		v.Time, err = time.Parse(time.RFC3339, stamp)
		if err != nil {
			return v, false, false
		}
		sparse = true
	}
	switch v.Event {
	case "started", "join", "leave", "sample", "stopped", "failed":
		return v, sparse, !v.Time.IsZero() && v.valid()
	}
	return v, false, false
}

var errNoSamples = errors.New("No complete server samples yet. Check the file or start the server with --trace.")

// A bounded tail also survives log rotation. Do not hold handles between
// refreshes or decode an entire night's trace to show its last minute.
func runtimeTail(path string) (runtimeHistory, error) {
	var h runtimeHistory
	f, err := openMonitorFile(path)
	if err != nil {
		return h, err
	}
	defer f.Close()
	st, err := f.Stat()
	if err != nil || !st.Mode().IsRegular() {
		return h, errNoSamples
	}
	start := max(0, st.Size()-48*1024)
	data := make([]byte, st.Size()-start)
	if _, err = f.ReadAt(data, start); err != nil {
		return h, err
	}
	if start > 0 {
		_, data, _ = bytes.Cut(data, []byte{'\n'})
	}
	for {
		line, rest, ok := bytes.Cut(data, []byte{'\n'})
		if !ok {
			break
		}
		data = rest
		if s, sparse, valid := decodeRecord(bytes.TrimSpace(line), st.ModTime()); valid {
			h.sparse = sparse
			h.add(s)
		}
	}
	if h.last.Event == "" {
		return h, errNoSamples
	}
	return h, nil
}

func runMonitor(ctx context.Context, args []string, out io.Writer) error {
	f := flag.NewFlagSet("monitor", flag.ContinueOnError)
	f.SetOutput(io.Discard)
	once := f.Bool("once", false, "print a snapshot")
	plain := f.Bool("plain", false, "plain text")
	stream := f.Bool("stream", false, "private monitor stream")
	path := f.String("follow", "", "log or trace path")
	root := f.String("profile-dir", "", "private host data")
	if f.Parse(args) != nil || f.NArg() != 0 || (*path != "" && *root != "") || (*stream && (*path != "" || *root != "" || *once)) {
		return errors.New("Check monitor options with monitor --help.")
	}
	screen := newDashboard(out, !*once && !*plain, *stream)
	screen.once = *once
	defer screen.close()
	if *stream {
		return streamDashboard(ctx, screen)
	}
	if *path == "" {
		if *root == "" {
			*root, _, _ = serverPaths()
		}
		if *root == "" {
			return errors.New("Choose a server profile directory or use --follow FILE.")
		}
		*path = filepath.Join(*root, "runtime", "trace.jsonl")
	}
	var h runtimeHistory
	var prev os.FileInfo
	ticker := time.NewTicker(time.Second)
	defer ticker.Stop()
	for {
		st, err := os.Stat(*path)
		if err == nil && !st.Mode().IsRegular() {
			return errors.New("The monitor needs a regular file.")
		}
		if err == nil && (prev == nil || st.Size() != prev.Size() || !st.ModTime().Equal(prev.ModTime()) || !os.SameFile(prev, st)) {
			var updated runtimeHistory
			updated, err = runtimeTail(*path)
			if err == nil {
				h = updated
				prev = st
			}
		}
		if err != nil && !errors.Is(err, os.ErrNotExist) && !errors.Is(err, errNoSamples) {
			return errors.New("Could not read the local server log or trace.")
		}
		if *once && h.last.Event == "" {
			return errNoSamples
		}
		if err = screen.draw(h, time.Now()); err != nil || *once {
			return err
		}
		select {
		case <-ctx.Done():
			return nil
		case <-ticker.C:
		}
	}
}

func streamDashboard(ctx context.Context, screen *dashboard) error {
	ch := make(chan runtimeSample, 1)
	go func() {
		defer close(ch)
		scan := bufio.NewScanner(os.Stdin)
		scan.Buffer(make([]byte, 2048), 2048)
		for scan.Scan() {
			v, _, ok := decodeRecord(scan.Bytes(), time.Time{})
			if !ok {
				continue
			}
			select {
			case ch <- v:
			case <-ctx.Done():
				return
			}
		}
	}()
	var h runtimeHistory
	ticker := time.NewTicker(time.Second)
	defer ticker.Stop()
	for {
		select {
		case <-ctx.Done():
			return nil
		case v, ok := <-ch:
			if !ok {
				return nil
			}
			h.add(v)
		case <-ticker.C:
		}
		if err := screen.draw(h, time.Now()); err != nil {
			return err
		}
	}
}
