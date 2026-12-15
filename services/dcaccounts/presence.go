package main

import (
	"bufio"
	"context"
	"encoding/binary"
	"encoding/json"
	"io"
	"strconv"
	"strings"
	"time"
)

const (
	rpcHandshake = iota
	rpcFrame
	rpcClose
	rpcPing
	rpcPong
)

type presencePipe interface {
	io.ReadWriteCloser
	SetWriteDeadline(time.Time) error
}

type activity struct {
	details, state string
	partySize      int
}

func parseActivity(line string, pid int) (activity, bool) {
	fields := strings.Split(line, "\t")
	if len(fields) != 4 || pid <= 0 || fields[0] != strconv.Itoa(pid) {
		return activity{}, false
	}
	for _, text := range fields[1:3] {
		if len(text) > 100 || strings.TrimSpace(text) == "" {
			return activity{}, false
		}
		for _, c := range text {
			if c < ' ' || c > '~' {
				return activity{}, false
			}
		}
	}
	n, err := strconv.ParseUint(fields[3], 10, 8)
	if err != nil || n > playerLimit {
		return activity{}, false
	}
	return activity{fields[1], fields[2], int(n)}, true
}

// IPC v1 uses little-endian opcodes and payload lengths. Discord's READY
// event can carry a user object. Never store, log or forward it.
type rpcPacket struct {
	op   uint32
	body []byte
}

func readRPC(r io.Reader) (rpcPacket, error) {
	var header [8]byte
	if _, err := io.ReadFull(r, header[:]); err != nil {
		return rpcPacket{}, err
	}
	op := binary.LittleEndian.Uint32(header[:4])
	size := binary.LittleEndian.Uint32(header[4:])
	if size > 64<<10 || op > rpcPong {
		return rpcPacket{}, errProtocol
	}
	packet := rpcPacket{op, make([]byte, size)}
	_, err := io.ReadFull(r, packet.body)
	return packet, err
}

func sendRPC(pipe presencePipe, op uint32, body []byte) error {
	if err := pipe.SetWriteDeadline(time.Now().Add(time.Second)); err != nil {
		return err
	}
	b := binary.LittleEndian.AppendUint32(nil, op)
	b = binary.LittleEndian.AppendUint32(b, uint32(len(body)))
	_, err := pipe.Write(append(b, body...))
	return err
}

func setActivity(pipe presencePipe, pid int, started int64, current *activity) error {
	const page = "https://neotions.itch.io/dangerous-cavern"
	var data map[string]any // A null activity clears Rich Presence on exit.
	if current != nil {
		data = map[string]any{
			"type": 0, "details": current.details, "state": current.state, "details_url": page,
			"timestamps": map[string]int64{"start": started},
			"buttons":    []map[string]string{{"label": "View on itch.io", "url": page}},
		}
		if current.partySize > 0 {
			data["party"] = map[string]any{"id": "dangerous-cavern", "size": [2]int{current.partySize, playerLimit}}
		}
	}
	body, err := json.Marshal(map[string]any{
		"cmd": "SET_ACTIVITY", "nonce": strconv.FormatInt(time.Now().UnixNano(), 10),
		"args": map[string]any{"pid": pid, "activity": data},
	})
	if err != nil {
		return err
	}
	return sendRPC(pipe, rpcFrame, body)
}

// Keep draining the game's pipe even if Discord isn't running. There is
// only one pending state, shared across retries. EOF revokes the activity.
func shareActivity(ctx context.Context, input io.Reader, pid int, open func() presencePipe, retry, interval time.Duration, access func(bool)) {
	ctx, cancel := context.WithCancel(ctx)
	defer cancel()
	updates := make(chan activity)
	go func() {
		defer close(updates)
		reader := bufio.NewReaderSize(input, maxLine)
		for {
			line, err := readLine(reader)
			if err != nil {
				return
			}
			if next, valid := parseActivity(line, pid); valid {
				select {
				case updates <- next:
				case <-ctx.Done():
					return
				}
			}
		}
	}()

	var current activity
	started := time.Now().Unix()
	var connect <-chan time.Time
	for {
		select {
		case <-ctx.Done():
			return
		case next, ok := <-updates:
			if !ok {
				return
			}
			current = next
			if connect == nil {
				connect = time.After(0)
			}
		case <-connect:
			if pipe := open(); pipe != nil {
				if !discordSession(ctx, pipe, updates, &current, pid, started, interval, access) {
					return
				}
			}
			connect = time.After(retry)
		}
	}
}

// Return true only when the desktop connection should be retried.
func discordSession(ctx context.Context, pipe presencePipe, updates <-chan activity, current *activity,
	pid int, started int64, interval time.Duration, access func(bool)) bool {
	defer access(false)
	defer pipe.Close()
	hello, _ := json.Marshal(map[string]any{"v": 1, "client_id": defaultDiscordID})
	if sendRPC(pipe, rpcHandshake, hello) != nil {
		return true
	}
	done := make(chan struct{})
	defer close(done)
	frames := make(chan rpcPacket)
	go func() {
		defer close(frames)
		for {
			frame, err := readRPC(pipe)
			if err != nil {
				return
			}
			select {
			case frames <- frame:
			case <-done:
				return
			}
		}
	}()
	readyTimeout := time.After(4 * time.Second)
	var cooldown <-chan time.Time
	var sent activity
	for {
		select {
		case <-ctx.Done():
			if sent != (activity{}) {
				_ = setActivity(pipe, pid, started, nil)
			}
			return false
		case next, ok := <-updates:
			if !ok {
				if sent != (activity{}) {
					_ = setActivity(pipe, pid, started, nil)
				}
				return false
			}
			*current = next
		case <-readyTimeout:
			return true
		case <-cooldown:
			cooldown = nil
		case frame, ok := <-frames:
			if !ok {
				return true
			}
			switch frame.op {
			case rpcPing:
				if sendRPC(pipe, rpcPong, frame.body) != nil {
					return true
				}
			case rpcFrame:
				var event struct {
					Evt  string
					Data struct{ User struct{ Username string } }
				}
				if json.Unmarshal(frame.body, &event) != nil || event.Evt == "ERROR" {
					return true
				}
				if event.Evt == "READY" {
					// Local solo hint only. Never send a username or account ID to the game.
					access(event.Data.User.Username == "neotions")
					readyTimeout = nil
				}
			case rpcPong:
			default:
				return true
			}
		}
		if readyTimeout == nil && cooldown == nil && sent != *current {
			if setActivity(pipe, pid, started, current) != nil {
				return true
			}
			sent = *current
			cooldown = time.After(interval)
		}
	}
}
