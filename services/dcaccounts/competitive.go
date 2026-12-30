package main

import (
	"bufio"
	"context"
	"errors"
	"fmt"
	"io"
	"net"
	"os"
	"os/exec"
	"strconv"
	"strings"
	"sync"
	"time"

	"birch.local/dcaccounts/internal/accounts"
	"birch.local/dcaccounts/internal/matchmaking"
)

// One supervisor per room. Register only a ready instance, keep it visible
// to name probes until Wait confirms exit, then discard its grants and retry.
// A room failure must never cancel the sibling room or the user service.
func runCompetitive(parent context.Context, listener net.Listener, path string, cfg hostConfig, p party, output io.Writer) error {
	store, err := openIdentities(cfg.profileDir)
	if err != nil {
		return err
	}
	defer store.Close()
	recorder, err := startRecorder(cfg.runtime, cfg.profileDir)
	if err != nil {
		return err
	}
	defer recorder.close()
	ctx, cancel := context.WithCancel(parent)
	defer cancel()
	rooms := &matchmaking.Directory[*accountHost]{}
	users := accounts.New(store, rooms.NameInUse)
	h := accountHost{config: cfg, party: p, users: users, rooms: rooms}
	cfg.awards = users
	modes := map[matchmaking.Room]string{matchmaking.Domination: "--domination", matchmaking.Assault: "--assault"}
	if cfg.featuredMap != "" {
		modes[matchmaking.Featured] = "--featured"
	}
	fmt.Fprintf(output, "%s gateway ready on TCP %d. Discord required. Starting %v.\n", gameTitle, p.address.Port(), modes)
	var workers sync.WaitGroup
	failed := make(chan error, len(modes))
	for which, mode := range modes {
		workers.Add(1)
		go func() {
			defer workers.Done()
			var stats *runtimeRecorder
			if which == matchmaking.Domination {
				stats = recorder
			}
			err := supervise(ctx, rooms, which, func() (*accountHost, func() error, error) {
				return startCompetitive(ctx, path, cfg, p, stats, mode)
			}, time.Second)
			if err != nil {
				failed <- err
			}
		}()
	}
	err = serve(ctx, listener, cfg.allows, 96, func(c net.Conn) { h.handle(ctx, c) })
	cancel()
	workers.Wait()
	close(failed)
	for failure := range failed {
		err = errors.Join(err, failure)
	}
	return err
}

func supervise(ctx context.Context, rooms *matchmaking.Directory[*accountHost], which matchmaking.Room, start func() (*accountHost, func() error, error), delay time.Duration) error {
	for ctx.Err() == nil {
		room, stop, err := start()
		if err == nil {
			rooms.Set(which, room)
			select {
			case <-ctx.Done():
			case <-room.exited:
			}
			err = stop()
			rooms.Set(which, nil)
			if ctx.Err() != nil {
				return err
			}
		}
		if ctx.Err() != nil {
			return nil
		}
		fmt.Fprintf(os.Stderr, "Competitive room %d unavailable. Retrying.\n", which)
		select {
		case <-ctx.Done():
			return nil
		case <-time.After(delay):
		}
	}
	return nil
}

func startCompetitive(ctx context.Context, path string, cfg hostConfig, p party, stats *runtimeRecorder, mode string) (*accountHost, func() error, error) {
	// Let the normal stop command flush rewards before a forced abort.
	child, abort := context.WithCancel(context.Background())
	cmd := exec.CommandContext(child, path, "--account-pipe", mode)
	if mode == "--featured" {
		if cfg.featuredMap == "" {
			cfg.featuredMap = "olympus"
		}
		cmd.Args = append(cmd.Args, cfg.featuredMap)
	}
	if stats != nil {
		cmd.Args = append(cmd.Args, "--runtime-stats")
	}
	separateCampaign(cmd)
	in, err := cmd.StdinPipe()
	if err != nil {
		abort()
		return nil, nil, err
	}
	out, err := cmd.StdoutPipe()
	if err != nil {
		in.Close()
		abort()
		return nil, nil, err
	}
	cmd.Stderr = os.Stderr
	if err = cmd.Start(); err != nil {
		in.Close()
		abort()
		return nil, nil, err
	}
	stream := bufio.NewReaderSize(out, maxLine)
	deadline := time.AfterFunc(45*time.Second, abort)
	stopStartup := context.AfterFunc(ctx, abort)
	line, err := readLine(stream)
	game := newCampaign(in, &profileStore{dir: cfg.profileDir, clientID: cfg.discord.clientID})
	// Do not publish the room before it can issue stable reward receipts.
	if err == nil && strings.HasPrefix(line, "READY ") {
		marker, readErr := readLine(stream)
		id, ok := strings.CutPrefix(marker, "INSTANCE ")
		if readErr != nil || !ok || game.identify(id) != nil {
			err = errProtocol
		}
	}
	deadline.Stop()
	stopStartup()
	port, ok := strings.CutPrefix(line, "READY ")
	n, parseErr := strconv.ParseUint(port, 10, 16)
	if err != nil || !ok || parseErr != nil || n == 0 {
		abort()
		in.Close()
		_ = cmd.Wait()
		return nil, nil, errors.New("Could not start competitive room " + mode + ".")
	}
	game.limit = dominationLimit
	if mode == "--assault" {
		game.limit = assaultLimit
	}
	if cfg.awards != nil {
		game.awards = cfg.awards
	}
	game.operations = io.Discard
	game.runtime = stats
	stats.send("started", 0, nil)
	done := make(chan struct{})
	var result error
	go func() {
		defer close(done)
		defer abort()
		eventsErr := game.readEvents(stream)
		if !errors.Is(eventsErr, io.EOF) {
			abort()
		}
		waitErr := cmd.Wait()
		if !game.stopped.Load() || !errors.Is(eventsErr, io.EOF) || waitErr != nil {
			stats.send("failed", 0, nil)
			result = errors.New("The native " + mode + " room did not confirm a complete shutdown.")
		} else {
			stats.send("stopped", 0, nil)
		}
	}()
	var shutdown sync.Once
	closeRoom := func() error {
		shutdown.Do(func() {
			defer time.AfterFunc(8*time.Second, abort).Stop()
			select {
			case <-done:
			default:
				_ = game.stop()
			}
			in.Close()
			<-done
		})
		return result
	}
	h := &accountHost{config: cfg, party: p, online: game.online.Load, gameAddr: net.JoinHostPort(loopback, port), issue: game.issue,
		nameInUse: game.nameInUse, exited: done}
	if cfg.runtime.log || cfg.runtime.trace {
		h.recorder = stats
	}
	return h, closeRoom, nil
}
