package main

import (
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"net"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// kMsgConnectionNumber is optional and has no authority. The public relay
// supplies its own process-local sequence, independently of login credentials.
func markGameConnection(game net.Conn, number uint64) error {
	frame := binary.LittleEndian.AppendUint64([]byte{6, 0xb1, 1, 0, 18, 0, 8, 0}, number)
	if err := game.SetWriteDeadline(time.Now().Add(handshakeTimeout)); err != nil {
		return err
	}
	if _, err := game.Write(frame); err != nil {
		return err
	}
	return game.SetWriteDeadline(time.Time{})
}

// A transport record describes one observation, not a claim about player
// intent. A native EOF following a client read error is usually relay teardown.
type transportRecord struct {
	Number     uint64 `json:"number"`
	First      string `json:"first"`
	Reason     string `json:"reason"`
	OSCode     uint64 `json:"os_code,omitempty"`
	Duration   int64  `json:"duration_ms,omitempty"`
	FromClient int64  `json:"from_client_bytes,omitempty"`
	ToClient   int64  `json:"to_client_bytes,omitempty"`
	InputAge   int64  `json:"input_idle_ms,omitempty"`
	OutputAge  int64  `json:"output_idle_ms,omitempty"`
	InputGap   int64  `json:"max_input_gap_ms,omitempty"`
	OutputGap  int64  `json:"max_output_gap_ms,omitempty"`
	WriteTime  int64  `json:"max_client_write_ms,omitempty"`
	Rejection  uint64 `json:"rejection,omitempty"`
	Deployment uint64 `json:"deployment,omitempty"`
	Flying     uint64 `json:"flying,omitempty"`
	Sequence   uint64 `json:"last_input_seq,omitempty"`
	Queued     uint64 `json:"queued_bytes,omitempty"`
	Drops      uint64 `json:"queue_drops,omitempty"`
}

func (v transportRecord) String() string {
	if v.First == "native" {
		return fmt.Sprintf("connection=%d native=%s rejection=%d deployment=%d flying=%d last_input_seq=%d queued_bytes=%d queue_drops=%d",
			v.Number, v.Reason, v.Rejection, v.Deployment, v.Flying, v.Sequence, v.Queued, v.Drops)
	}
	return fmt.Sprintf("connection=%d first=%s reason=%s os_code=%d duration_ms=%d from_client_bytes=%d to_client_bytes=%d input_idle_ms=%d output_idle_ms=%d max_input_gap_ms=%d max_output_gap_ms=%d max_client_write_ms=%d",
		v.Number, v.First, v.Reason, v.OSCode, v.Duration, v.FromClient, v.ToClient, v.InputAge, v.OutputAge, v.InputGap, v.OutputGap, v.WriteTime)
}

func parsePeer(line string) (transportRecord, bool) {
	var v transportRecord
	fields := strings.Split(line, " ")
	if len(fields) != 8 {
		return v, false
	}
	switch fields[1] {
	case "admitted", "resumed", "join_rejected", "resume_rejected", "eof", "read_error", "write_error", "protocol", "handshake_timeout", "replaced", "unknown":
		v.First, v.Reason = "native", fields[1]
	default:
		return v, false
	}
	for i, field := range []*uint64{&v.Number, nil, &v.Rejection, &v.Deployment, &v.Flying, &v.Sequence, &v.Queued, &v.Drops} {
		if field != nil {
			n, err := strconv.ParseUint(fields[i], 10, 64)
			if err != nil {
				return v, false
			}
			*field = n
		}
	}
	return v, v.Number != 0 && v.Rejection <= 255 && v.Deployment <= 7 && v.Flying <= 1 && v.Sequence <= 0xffffffff
}

// Each direction has one writer. Read both only after both copies return.
// Do not retain payloads, peer addresses or free-form operating system errors.
type relayWriter struct {
	dst               io.Writer
	last              time.Time
	gap, longestWrite time.Duration
	bytes             int64
	failed            bool
}

func (w *relayWriter) Write(p []byte) (int, error) {
	start := time.Now()
	n, err := w.dst.Write(p)
	end := time.Now()
	w.longestWrite = max(w.longestWrite, end.Sub(start))
	if n > 0 {
		w.gap = max(w.gap, end.Sub(w.last))
		w.last = end
		w.bytes += int64(n)
	}
	w.failed = err != nil || n != len(p)
	return n, err
}

type relayStats struct {
	start            time.Time
	toClient, toHost relayWriter
	record           transportRecord
}

func (s *relayStats) begin(client, host net.Conn) {
	s.start = time.Now()
	s.toClient = relayWriter{dst: client, last: s.start}
	s.toHost = relayWriter{dst: host, last: s.start}
}

func (s *relayStats) finish(outbound bool, err error, end time.Time) {
	v := &s.record
	switch {
	case outbound && s.toHost.failed:
		v.First = "host_write"
	case outbound:
		v.First = "client_read"
	case s.toClient.failed:
		v.First = "client_write"
	default:
		v.First = "host_read"
	}
	v.Reason = relayEnd(err)
	var code syscall.Errno
	if errors.As(err, &code) {
		v.OSCode = uint64(code)
		// Include Winsock's WSAECONNRESET and WSAECONNABORTED.
		if code == syscall.ECONNRESET || code == 10054 {
			v.Reason = "reset"
		} else if code == syscall.ECONNABORTED || code == 10053 {
			v.Reason = "aborted"
		}
	}
	if errors.Is(err, io.ErrUnexpectedEOF) {
		v.Reason = "truncated"
	}
	var timeout net.Error
	if errors.As(err, &timeout) && timeout.Timeout() {
		v.Reason = "timeout"
	}
	v.Duration = end.Sub(s.start).Milliseconds()
	v.FromClient, v.ToClient = s.toHost.bytes, s.toClient.bytes
	v.InputAge = max(0, end.Sub(s.toHost.last).Milliseconds())
	v.OutputAge = max(0, end.Sub(s.toClient.last).Milliseconds())
	v.InputGap, v.OutputGap = s.toHost.gap.Milliseconds(), s.toClient.gap.Milliseconds()
	v.WriteTime = s.toClient.longestWrite.Milliseconds()
}

// The relay goroutines finish before runHost closes the sinks. They must not
// read or modify the campaign reader's last aggregate or dashboard history.
func (r *runtimeRecorder) transport(record transportRecord) {
	if r == nil {
		return
	}
	sample := runtimeSample{Time: time.Now().UTC(), Event: "transport", Transport: &record}
	r.log.offer(sample)
	r.trace.offer(sample)
}
