package main

import (
	"bufio"
	"context"
	"encoding/json"
	"fmt"
	"io"
	"net/netip"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"time"
	"unicode"
	"unicode/utf8"
)

const (
	feedbackTextBytes  = 800
	feedbackInboxBytes = 8 << 20
	feedbackPerMinute  = 30
	feedbackPerPeer    = 3
)

var feedbackVersion = regexp.MustCompile("^(development|[0-9]{1,4}([.][0-9]{1,4}){2,3})$")

func validFeedback(kind, text string) bool {
	if (kind != "bug" && kind != "suggestion") || len(text) == 0 || len(text) > feedbackTextBytes || !utf8.ValidString(text) {
		return false
	}
	visible := false
	for _, c := range text {
		if unicode.IsControl(c) || c == '\u2028' || c == '\u2029' {
			return false
		}
		if unicode.IsGraphic(c) && !unicode.IsSpace(c) {
			visible = true
		}
	}
	return visible
}

// One short-lived helper per deliberate Send. Keep the message off the command
// line, and never repeat a submission if we lose the acknowledgement.
func runFeedback(parent context.Context, input io.Reader, resolve func(context.Context) (party, error)) string {
	request := make(chan string, 1)
	go func() {
		r := bufio.NewReaderSize(input, maxLine)
		kind, err := readLine(r)
		if err == nil {
			text, err := readLine(r)
			if err == nil && r.Buffered() == 0 && validFeedback(kind, text) {
				request <- kind + " " + text
				return
			}
		}
		request <- ""
	}()
	var body string
	select {
	case <-parent.Done():
		return "UNAVAILABLE"
	case <-time.After(2 * time.Second):
		return "INVALID"
	case body = <-request:
		if body == "" {
			return "INVALID"
		}
	}
	ctx, cancel := context.WithTimeout(parent, 5*time.Second)
	defer cancel()
	p, err := resolve(ctx)
	if err != nil {
		return "OFFLINE"
	}
	conn, err := p.dial(ctx)
	if err != nil {
		return "OFFLINE"
	}
	defer conn.Close()
	deadline, _ := ctx.Deadline()
	conn.SetDeadline(deadline)
	if _, err = fmt.Fprintln(conn, "FEEDBACK", gameVersion, body); err != nil {
		return "UNAVAILABLE"
	}
	reply, err := readLine(bufio.NewReaderSize(conn, maxLine))
	if err == nil {
		switch reply {
		case "SENT", "LIMIT", "INVALID":
			return reply
		}
	}
	return "UNAVAILABLE"
}

type feedbackRecord struct {
	UTC     time.Time `json:"utc"`
	Version string    `json:"version"`
	Kind    string    `json:"kind"`
	Text    string    `json:"text"`
}

type feedbackInbox struct {
	mu     sync.Mutex
	recent [feedbackPerMinute]struct {
		peer netip.Addr
		at   time.Time
	}
	next int
}

// Called under the inbox lock. Peer addresses exist only in this fixed
// in-memory window and are never attached to messages or account data.
func (in *feedbackInbox) allow(peer netip.Addr, now time.Time) bool {
	count := 0
	for _, attempt := range in.recent {
		if attempt.peer == peer && now.Sub(attempt.at) < time.Minute {
			count++
		}
	}
	oldest := &in.recent[in.next]
	if count >= feedbackPerPeer || now.Sub(oldest.at) < time.Minute {
		return false
	}
	oldest.peer, oldest.at = peer, now
	in.next = (in.next + 1) % len(in.recent)
	return true
}

func (in *feedbackInbox) submit(dir string, peer netip.Addr, body string) string {
	version, rest, _ := strings.Cut(body, " ")
	kind, text, _ := strings.Cut(rest, " ")
	if !feedbackVersion.MatchString(version) || !validFeedback(kind, text) {
		return "INVALID"
	}
	in.mu.Lock()
	defer in.mu.Unlock()
	now := time.Now()
	if !in.allow(peer, now) {
		return "LIMIT"
	}
	record := feedbackRecord{UTC: now.UTC(), Version: version, Kind: kind, Text: strings.TrimSpace(text)}
	if !record.appendTo(filepath.Join(dir, "feedback")) {
		return "UNAVAILABLE"
	}
	return "SENT"
}

// Only this service writes the inbox. Fail closed on a full or torn file
// until the operator archives it, preserving all prior submissions.
func (record feedbackRecord) appendTo(dir string) bool {
	line, err := json.Marshal(record)
	if err != nil || os.MkdirAll(dir, 0700) != nil {
		return false
	}
	line = append(line, '\n')
	file, err := os.OpenFile(filepath.Join(dir, "inbox.jsonl"), os.O_CREATE|os.O_RDWR|os.O_APPEND, 0600)
	if err != nil {
		return false
	}
	defer file.Close()
	info, err := file.Stat()
	if err != nil || !info.Mode().IsRegular() || info.Size()+int64(len(line)) > feedbackInboxBytes {
		return false
	}
	if info.Size() > 0 {
		var last [1]byte
		if _, err := file.ReadAt(last[:], info.Size()-1); err != nil || last[0] != '\n' {
			return false
		}
	}
	if _, err = file.Write(line); err != nil {
		return false
	}
	return file.Sync() == nil
}
