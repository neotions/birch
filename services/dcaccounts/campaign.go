package main

import (
	"bufio"
	"context"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"sync/atomic"
	"time"
)

var errAccountData = errors.New("Could not save or load a player profile. Check the server's private data directory.")

const maxCampaignLine = 512 // Native account pipe limit, excluding line endings.

// The native simulation is the only producer of SAVE records. No game socket
// or browser request supplies a class or an experience value.
type campaign struct {
	instance   string
	awards     interface{ Official(string, string) error }
	limit      int
	mu         sync.Mutex
	in         io.Writer
	profiles   *profileStore
	replies    chan string
	online     atomic.Int32
	stopped    atomic.Bool
	operations io.Writer
	runtime    *runtimeRecorder
}

func newCampaign(in io.Writer, profiles *profileStore) *campaign {
	return &campaign{limit: playerLimit, in: in, profiles: profiles, replies: make(chan string, 1)}
}

func (c *campaign) lastPlayer() time.Time {
	info, err := os.Stat(filepath.Join(c.profiles.dir, "last-player.utc"))
	if err != nil {
		return time.Time{}
	}
	return info.ModTime()
}

func (c *campaign) recordActivity() {
	if c.operations == nil {
		return
	}
	// Keep one private timestamp even across restarts, without persisting
	// player identities or appending an unbounded log.
	f, err := os.OpenFile(filepath.Join(c.profiles.dir, "last-player.utc"),
		os.O_WRONLY|os.O_CREATE|os.O_TRUNC, 0600)
	if err == nil {
		err = f.Sync()
		closeErr := f.Close()
		if err == nil {
			err = closeErr
		}
	}
	if err != nil {
		fmt.Fprintln(c.operations, "Could not record recent player activity.")
	}
}

func parseLocation(fields []string) (location, error) {
	if len(fields) != 12 {
		return location{}, errProtocol
	}
	area, aErr := strconv.ParseUint(fields[0], 10, 8)
	checkpoint, cErr := strconv.ParseUint(fields[1], 10, 8)
	if aErr != nil || cErr != nil {
		return location{}, errProtocol
	}
	loc := location{Area: uint8(area), Checkpoint: uint8(checkpoint)}
	for i, field := range loc.poseFields() {
		v, err := strconv.ParseFloat(fields[2+i], 32)
		if err != nil {
			return location{}, errProtocol
		}
		*field = float32(v)
	}
	if !loc.valid() {
		return location{}, errProtocol
	}
	return loc, nil
}

func (l location) wire() string {
	b := strconv.AppendUint(nil, uint64(l.Area), 10)
	b = strconv.AppendUint(append(b, ' '), uint64(l.Checkpoint), 10)
	for _, field := range l.poseFields() {
		b = strconv.AppendFloat(append(b, ' '), float64(*field), 'g', -1, 32)
	}
	return string(b)
}

func (c *campaign) identify(value string) error {
	if _, err := hex.DecodeString(value); err != nil || len(value) != 32 || value != strings.ToLower(value) || c.instance != "" {
		return errProtocol
	}
	c.instance = value
	return nil
}

func (c *campaign) readEvents(stream *bufio.Reader) error {
	defer close(c.replies)
	for {
		line, err := readLine(stream)
		if err != nil {
			return err
		}
		if len(line) > maxCampaignLine {
			return errProtocol
		}
		if c.stopped.Load() {
			return errProtocol
		}
		if value, ok := strings.CutPrefix(line, "INSTANCE "); ok && !persistentCharacters {
			if err := c.identify(value); err != nil {
				return err
			}
			continue
		}
		if event, ok := strings.CutPrefix(line, "REWARD "); ok && c.awards != nil {
			if c.instance == "" {
				return errProtocol
			}
			if err := c.awards.Official(c.instance, event); err != nil {
				return err
			}
			continue
		}
		if line == "STOPPED" {
			c.stopped.Store(true)
			continue
		}
		if count, ok := strings.CutPrefix(line, "ONLINE "); ok {
			n, err := strconv.ParseUint(count, 10, 8)
			if err != nil || n > uint64(c.limit) {
				return errProtocol
			}
			previous := c.online.Swap(int32(n))
			if int32(n) > previous {
				c.runtime.send("join", int(n), nil)
			} else if int32(n) < previous {
				c.runtime.send("leave", int(n), nil)
			}
			if n > 0 || previous > 0 {
				c.recordActivity()
			}
			continue
		}
		if c.runtime != nil && strings.HasPrefix(line, "RUNTIME ") {
			if payload, ok := strings.CutPrefix(line, "RUNTIME peer "); ok && !persistentCharacters {
				if peer, valid := parsePeer(payload); valid {
					c.runtime.transport(peer)
				} else {
					c.runtime.skipped++
				}
				continue
			}
			values, valid := parseRuntime(line[len("RUNTIME "):])
			if !valid {
				// Losing a diagnostic must never end a party or prevent a save.
				c.runtime.skipped++
				continue
			}
			c.runtime.send("sample", int(c.online.Load()), &values)
			continue
		}
		if payload, ok := strings.CutPrefix(line, "METRICS "); ok {
			fields := strings.Fields(payload)
			if len(fields) != 4 {
				return errProtocol
			}
			var values [4]uint64
			for i, field := range fields {
				value, err := strconv.ParseUint(field, 10, 64)
				if err != nil {
					return errProtocol
				}
				values[i] = value
			}
			online := c.online.Load()
			if online > 0 {
				c.recordActivity()
			}
			if c.operations != nil {
				fmt.Fprintf(c.operations, "Campaign ticks=%d online=%d p95_us=%d p99_us=%d queue_age_ticks=%d\n",
					values[0], online, values[1], values[2], values[3])
			}
			continue
		}
		if line == "ERROR" || strings.HasPrefix(line, "TICKET ") || (!persistentCharacters && (line == "IN_USE" || line == "FREE")) {
			select {
			case c.replies <- line:
			default:
				return errProtocol
			}
			continue
		}
		if !persistentCharacters {
			return errProtocol
		}
		fields := strings.Split(line, " ")
		travel := fields[0] == "SAVE6"
		if len(fields) < 7 || (!travel && fields[0] != "SAVE") || !validDiscordID(fields[1]) {
			return errProtocol
		}
		class, err := strconv.ParseUint(fields[2], 10, 8)
		xp, xpErr := strconv.ParseFloat(fields[3], 32)
		coins, coinErr := strconv.ParseUint(fields[4], 10, 32)
		flags, flagErr := strconv.ParseUint(fields[5], 10, 8)
		expiry, timeErr := strconv.ParseUint(fields[6], 10, 64)
		if coinErr != nil || flagErr != nil || timeErr != nil {
			return errProtocol
		}
		p := profile{Class: uint8(class), XP: float32(xp), Coins: uint32(coins), Unlocks: uint8(flags), FeastUntil: expiry}
		if len(fields) >= 8 {
			layout, e := strconv.ParseUint(fields[7], 10, 64)
			if e != nil {
				return errProtocol
			}
			p.Layout = layout
			if len(fields) >= 9 {
				n, err := strconv.ParseUint(fields[8], 10, 64)
				if err != nil {
					return errProtocol
				}
				p.Skills = n
			}
		}
		place := 9
		if travel {
			// SAVE6 always carries both deadlines and an explicit location or a single zero.
			if len(fields) < 12 {
				return errProtocol
			}
			home, homeErr := strconv.ParseUint(fields[9], 10, 64)
			matter, matterErr := strconv.ParseUint(fields[10], 10, 64)
			if homeErr != nil || matterErr != nil {
				return errProtocol
			}
			p.ReturnUntil, p.MatterUntil = home, matter
			place = 11
			if len(fields) == 12 && fields[11] == "0" {
				place = len(fields)
			}
		} else if p.Unlocks >= strangeMatter {
			return errProtocol
		}
		if len(fields) > place {
			loc, e := parseLocation(fields[place:])
			if e != nil {
				return errProtocol
			}
			p.Location = loc
		}
		if err != nil || xpErr != nil || !validProfile(p) {
			return errProtocol
		}
		if c.profiles.save(fields[1], p) != nil {
			return errAccountData
		}
		if c.runtime != nil {
			c.runtime.saves++
		}
	}
}

func (c *campaign) stop() error {
	c.mu.Lock()
	defer c.mu.Unlock()
	_, err := io.WriteString(c.in, "STOP\n")
	return err
}

func (c *campaign) issue(id, name string) (string, error) {
	return c.issueVerified(id, name, "")
}

func (s *profileStore) wandOwner(id, providerName string) bool {
	if providerName == "" || strings.ContainsAny(providerName, " \r\n\t") {
		return false
	}
	key, err := s.key(id)
	if err != nil {
		return false
	}
	private, err := os.ReadFile(filepath.Join(s.dir, "magic-wand.owner"))
	return err == nil && strings.TrimSpace(string(private)) == hex.EncodeToString(key[:])+" "+providerName
}

func (c *campaign) issueVerified(id, name, providerName string) (string, error) {
	if (id != "0" && !validDiscordID(id)) || !validName(name) {
		return "", errProtocol
	}
	// Exactly one outstanding request. SAVE records can arrive at any time.
	c.mu.Lock()
	defer c.mu.Unlock()
	request := fmt.Sprintf("ISSUE %s %s\n", id, name)
	if persistentCharacters && id != "0" {
		saved, ok, err := c.profiles.load(id)
		if err != nil {
			return "", errAccountData
		}
		if ok {
			xp := strconv.FormatFloat(float64(saved.XP), 'g', -1, 32)
			if saved.ReturnUntil != 0 || saved.MatterUntil != 0 || saved.Unlocks >= strangeMatter {
				place := "0"
				if saved.Location.Area != 0 {
					place = saved.Location.wire()
				}
				request = fmt.Sprintf("RESTORE6 %s %d %s %d %d %d %d %d %d %d %s %s\n",
					id, saved.Class, xp, saved.Coins, saved.Unlocks, saved.FeastUntil, saved.Layout,
					saved.Skills, saved.ReturnUntil, saved.MatterUntil, place, name)
			} else if saved.Location.Area != 0 {
				request = fmt.Sprintf("RESTORE5 %s %d %s %d %d %d %d %d %s %s\n", id, saved.Class, xp, saved.Coins, saved.Unlocks, saved.FeastUntil, saved.Layout, saved.Skills, saved.Location.wire(), name)
			} else if saved.Skills != 0 {
				request = fmt.Sprintf("RESTORE4 %s %d %s %d %d %d %d %d %s\n", id, saved.Class, xp, saved.Coins, saved.Unlocks, saved.FeastUntil, saved.Layout, saved.Skills, name)
			} else {
				request = fmt.Sprintf("RESTORE %s %d %s %d %d %d %d %s\n", id, saved.Class, xp, saved.Coins, saved.Unlocks, saved.FeastUntil, saved.Layout, name)
			}
		}
	}
	if persistentCharacters && id != "0" && c.profiles.wandOwner(id, providerName) {
		request = "WAND " + request
	}
	if len(request)-1 > maxCampaignLine {
		return "", errProtocol
	}
	if _, err := io.WriteString(c.in, request); err != nil {
		return "", errProtocol
	}
	line, open := <-c.replies
	token, ok := strings.CutPrefix(line, "TICKET ")
	if !open || !ok || !validTicket(token) {
		return "", errProtocol
	}
	return token, nil
}

// Name probes share the serialized issue pipe. Never let a late reply become
// the answer to a different command. If a request times out, one goroutine
// drains it under the same lock. Other probes fail closed while it is busy.
func (c *campaign) nameInUse(ctx context.Context, name string) (bool, error) {
	if !validName(name) || strings.Contains(name, " ") || !c.mu.TryLock() {
		return false, errProtocol
	}
	reply := make(chan string, 1)
	go func() {
		defer c.mu.Unlock()
		defer close(reply)
		if _, err := fmt.Fprintln(c.in, "NAME_IN_USE", name); err == nil {
			reply <- <-c.replies
		}
	}()
	select {
	case <-ctx.Done():
		return false, ctx.Err()
	case line := <-reply:
		switch line {
		case "IN_USE":
			return true, nil
		case "FREE":
			return false, nil
		default:
			return false, errProtocol
		}
	}
}
