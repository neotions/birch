package main

import (
	"bufio"
	"context"
	"crypto/ed25519"
	"crypto/sha256"
	"crypto/tls"
	"errors"
	"fmt"
	"io"
	"net"
	"net/netip"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"sync/atomic"
	"time"
)

const loopback = "127.0.0.1"
const playerLimit = 5
const dominationLimit = 32

var (
	errInvalidUsername = errors.New("Choose a 3-16 character pilot name using letters, numbers, - or _. No spaces.")
	errTakenUsername   = errors.New("That Bit Titan username is taken. Choose another pilot name.")
)

type identityRegistry interface {
	resolve(ctx context.Context, subject, requested string) (id, name string, err error)
	Close() error
}

type hostConfig struct {
	awards                 interface{ official(string, string) error }
	featuredMap            string
	runtime                runtimeConfig
	bind, advertise, allow netip.Addr
	port                   uint16
	discordOnly            bool
	discord                discordProvider
	profileDir             string
	serverKey              ed25519.PrivateKey
}

// This suffix directs the join menu. handle enforces the actual server policy
// independently of anything a client chooses to display or send.
func (c hostConfig) loginHint() string {
	if c.discordOnly {
		return "/discord"
	}
	if c.discord.clientID == "" {
		return "/guest"
	}
	return ""
}

func (c hostConfig) allows(peer netip.Addr) bool {
	return !c.allow.IsValid() || peer == c.allow || peer == c.bind || (c.serverKey != nil && peer.IsLoopback())
}

func validName(s string) bool {
	if len(s) == 0 || len(s) > 16 || s[0] == ' ' || s[len(s)-1] == ' ' || strings.Contains(s, "  ") {
		return false
	}
	letterOrNumber := false
	for _, c := range s {
		switch {
		case c >= 'A' && c <= 'Z', c >= 'a' && c <= 'z', c >= '0' && c <= '9':
			letterOrNumber = true
		case c == ' ', c == '-', c == '_':
		default:
			return false
		}
	}
	return letterOrNumber
}

func validTicket(token string) bool {
	n, err := strconv.ParseUint(token, 16, 64)
	return err == nil && n != 0 && len(token) <= 16 && strconv.FormatUint(n, 16) == token
}

type accountHost struct {
	identities       identityRegistry
	domination, eden *accountHost
	recorder         *runtimeRecorder
	nextConnection   atomic.Uint64

	online        func() int32
	config        hostConfig
	party         party
	gameAddr      string
	issue         func(string, string) (string, error)
	issueVerified func(string, string, string) (string, error)
	access        tunnelAccess
	feedback      feedbackInbox
}

func (h *accountHost) handle(ctx context.Context, conn net.Conn) {
	conn.SetDeadline(time.Now().Add(handshakeTimeout))
	r := bufio.NewReaderSize(conn, maxLine)
	first, err := readLine(r)
	if err != nil {
		return
	}
	limit := playerLimit
	// EDEN is the existing authenticated route for the curated room.
	featured := strings.HasPrefix(first, "EDEN ")
	if featured {
		if h.eden == nil {
			return
		}
		h = h.eden
		limit = dominationLimit
		first = strings.TrimPrefix(first, "EDEN ")
	} else if strings.HasPrefix(first, "DOM ") {
		if h.domination == nil {
			return
		}
		h = h.domination
		limit = dominationLimit
		first = strings.TrimPrefix(first, "DOM ")
	} else if h.domination != nil && !persistentCharacters {
		// Public status and feedback still accept the unprefixed helper protocol.
		// A retired client must not be admitted to a match as a free-roam pilot.
		if first != "STATUS" && !strings.HasPrefix(first, "FEEDBACK ") {
			return
		}
		h = h.domination
		limit = dominationLimit
	}
	if first == "STATUS" && h.config.serverKey != nil && h.online != nil {
		// Older status probes and feedback read only the first line.
		fmt.Fprintf(conn, "ONLINE %d %d\nVERSION %s\n", h.online(), limit, gameVersion)
		if featured && h.config.featuredMap != "" {
			fmt.Fprintln(conn, "MAP", h.config.featuredMap)
		}
		return
	}
	if request, ok := strings.CutPrefix(first, "FEEDBACK "); ok {
		// Public menu action on the configured server only. Never issue a
		// ticket, reserve a player slot or touch a character for feedback.
		peer, tcp := conn.RemoteAddr().(*net.TCPAddr)
		if !tcp || h.config.serverKey == nil || h.online == nil || h.config.profileDir == "" {
			fmt.Fprintln(conn, "UNAVAILABLE")
			return
		}
		fmt.Fprintln(conn, h.feedback.submit(h.config.profileDir, peer.AddrPort().Addr().Unmap(), request))
		return
	}
	op, tail, ok := strings.Cut(first, " ")
	store, _ := h.identities.(interface {
		session(string) (string, string, error)
		issueSession(string) (string, error)
		profile(string, string) string
	})
	if op == "PROFILE" && store != nil && h.config.serverKey != nil {
		token, request, found := strings.Cut(tail, " ")
		if found {
			fmt.Fprintln(conn, store.profile(token, request))
		}
		return
	}
	key, name, _ := strings.Cut(tail, " ")
	if !ok {
		return
	}
	if op == "PLAY" && tail == key {
		if h.config.serverKey != nil {
			release := h.access.acquire(key)
			if release == nil {
				return
			}
			defer release()
		} else if !h.party.authorize(key) {
			return
		}
		var number uint64
		var stats *relayStats
		if h.recorder != nil {
			number = h.nextConnection.Add(1)
			stats = &relayStats{}
		} else if relayTrace() != nil {
			number = connectionNumber(r)
		}
		traceRelay("host-relay", number, "attempt")
		dialer := net.Dialer{Timeout: 3 * time.Second}
		game, err := dialer.DialContext(ctx, "tcp4", h.gameAddr)
		if err != nil {
			traceRelay("host-relay", number, "dial-failed")
			h.recorder.transport(transportRecord{Number: number, First: "host_dial", Reason: "failed"})
			return
		}
		defer game.Close()
		if stats != nil {
			// Mark only this private loopback stream. Unmodified clients send
			// the same join frame and the native host still checks their ticket.
			if err := markGameConnection(game, number); err != nil {
				h.recorder.transport(transportRecord{Number: number, First: "host_write", Reason: "marker_failed"})
				return
			}
		}
		conn.SetDeadline(time.Time{})
		relay(conn, r, game, "host-relay", number, stats)
		if stats != nil {
			stats.record.Number = number
			if ctx.Err() != nil {
				stats.record.Reason = "shutdown"
			}
			h.recorder.transport(stats.record)
		}
		return
	}
	if !h.party.authorize(key) || (!validName(name) && !(op == "resume@"+gameVersion && len(name) == 43)) {
		return
	}
	login := store != nil && h.config.serverKey != nil && op == "login@"+gameVersion
	restore := store != nil && h.config.serverKey != nil && op == "resume@"+gameVersion
	if h.config.serverKey != nil {
		// Recheck on every join, including when the server updated after
		// the menu's last status poll. Never start OAuth for a stale build.
		if !login && !restore && op != "discord@"+gameVersion {
			fmt.Fprintln(conn, "VERSION", gameVersion)
			return
		}
		op = "discord"
	}
	if !login && h.online != nil && h.online() >= int32(limit) {
		fmt.Fprintln(conn, "FULL")
		return
	}
	subject := "0"
	var provider discordUser
	if restore {
		subject, name, err = store.session(name)
		if err != nil {
			fmt.Fprintln(conn, "SIGNEDOUT")
			return
		}
	} else {
		switch op {
		case "guest":
			if h.config.discordOnly {
				fmt.Fprintln(conn, "DENIED")
				return
			}
		case "discord":
			if h.config.discord.clientID == "" {
				fmt.Fprintln(conn, "DISABLED")
				return
			}
			conn.SetDeadline(time.Now().Add(loginTimeout))
			verifier := randomString(32)
			sum := sha256.Sum256([]byte(verifier))
			fmt.Fprintf(conn, "AUTH %s %s\n", h.config.discord.clientID, rawURL.EncodeToString(sum[:]))
			line, err := readLine(r)
			code, ok := strings.CutPrefix(line, "CODE ")
			if err != nil || !ok || !validDiscordCode(code) {
				return
			}
			// Only this host has the verifier. No OAuth token enters the game,
			// the party invite, the game wire or the browser callback page.
			subject, err = h.config.discord.identifyAccount(ctx, code, verifier, &provider)
			if err != nil || !validDiscordID(subject) {
				fmt.Fprintln(conn, "REJECTED")
				return
			}
		default:
			return
		}
	}
	// Only authenticated competitive rooms use permanent Bit Titan names.
	// Never issue a ticket with the provider ID if storage fails.
	if h.identities != nil && !restore {
		lookup, cancel := context.WithTimeout(ctx, 5*time.Second)
		subject, name, err = h.identities.resolve(lookup, subject, name)
		cancel()
		switch {
		case errors.Is(err, errInvalidUsername):
			fmt.Fprintln(conn, "NAME_INVALID")
			return
		case errors.Is(err, errTakenUsername):
			fmt.Fprintln(conn, "NAME_TAKEN")
			return
		case err != nil:
			fmt.Fprintln(conn, "ACCOUNT_UNAVAILABLE")
			return
		}
	}
	if login {
		token, e := store.issueSession(subject)
		if e == nil {
			// Older helpers read only the first line. Only the signed-in owner's
			// helper gets the CDN path, never the match host or the roster.
			fmt.Fprintf(conn, "SESSION %s\nAVATAR %s\n", token, provider.avatarPath())
		}
		return
	}
	issue := h.issue
	if h.issueVerified != nil && provider.Username != "" && subject != "0" {
		issue = func(id, display string) (string, error) {
			return h.issueVerified(id, display, provider.Username)
		}
	}
	ticket, err := issue(subject, name)
	if errors.Is(err, errAccountData) {
		fmt.Fprintln(conn, "PROFILE")
		return
	}
	if err != nil {
		fmt.Fprintln(conn, "BUSY")
		return
	}
	if h.config.serverKey != nil {
		key := h.access.issue()
		if key == "" {
			fmt.Fprintln(conn, "BUSY")
			return
		}
		fmt.Fprintln(conn, "TICKET", ticket, key)
		return
	}
	fmt.Fprintln(conn, "TICKET", ticket)
}

// Run each competitive simulation behind the same authenticated TLS endpoint.
// Each world has its own loopback listener, one-use tickets and tunnel grants.
func startCompetitive(ctx context.Context, path string, cfg hostConfig, p party, cancel context.CancelFunc, mode string) (*accountHost, func(), error) {
	child, stop := context.WithCancel(ctx)
	cmd := exec.CommandContext(child, path, "--account-pipe", mode)
	if mode == "--featured" {
		if cfg.featuredMap == "" {
			cfg.featuredMap = "olympus"
		}
		cmd.Args = append(cmd.Args, cfg.featuredMap)
	}
	separateCampaign(cmd)
	in, err := cmd.StdinPipe()
	if err != nil {
		stop()
		return nil, nil, err
	}
	out, err := cmd.StdoutPipe()
	if err != nil {
		in.Close()
		stop()
		return nil, nil, err
	}
	cmd.Stderr = os.Stderr
	if err = cmd.Start(); err != nil {
		in.Close()
		stop()
		return nil, nil, err
	}
	stream := bufio.NewReaderSize(out, maxLine)
	deadline := time.AfterFunc(45*time.Second, stop)
	line, err := readLine(stream)
	deadline.Stop()
	port, ok := strings.CutPrefix(line, "READY ")
	n, parseErr := strconv.ParseUint(port, 10, 16)
	if err != nil || !ok || parseErr != nil || n == 0 {
		stop()
		in.Close()
		_ = cmd.Wait()
		return nil, nil, errors.New("Could not start competitive room " + mode + ".")
	}
	game := newCampaign(in, &profileStore{dir: cfg.profileDir, clientID: cfg.discord.clientID})
	game.limit = dominationLimit
	game.awards = cfg.awards
	game.operations = io.Discard
	done := make(chan struct{})
	go func() {
		defer close(done)
		_ = game.readEvents(stream)
		stop()
		_ = cmd.Wait()
		cancel()
	}()
	closeRoom := func() { stop(); in.Close(); <-done }
	return &accountHost{online: game.online.Load, config: cfg, party: p, gameAddr: net.JoinHostPort(loopback, port), issue: game.issue}, closeRoom, nil
}

func runHost(parent context.Context, cfg hostConfig, output io.Writer) error {
	ctx, cancel := context.WithCancel(parent)
	defer cancel()
	unlock, err := lockProfileDir(cfg.profileDir)
	if err != nil {
		return err
	}
	defer unlock()
	listener, err := net.ListenTCP("tcp4", net.TCPAddrFromAddrPort(netip.AddrPortFrom(cfg.bind, cfg.port)))
	if err != nil {
		return errors.New("Cannot listen on this address and TCP port. Check whether another host is using it.")
	}
	defer listener.Close()
	var tlsCfg *tls.Config
	var pin [sha256.Size]byte
	if cfg.serverKey != nil {
		tlsCfg, pin, err = serverTLS(cfg.serverKey)
	} else {
		tlsCfg, pin, err = sessionTLS()
	}
	if err != nil {
		return errors.New("Could not prepare the private session certificate.")
	}
	p := party{listener.Addr().(*net.TCPAddr).AddrPort(), pin, randomString(16)}
	if cfg.serverKey != nil {
		p.key = "server"
	}
	exe, err := os.Executable()
	if err != nil {
		return err
	}
	hostPath := filepath.Join(filepath.Dir(exe), nativeHostExecutable)
	if cfg.serverKey != nil {
		check, stop := context.WithTimeout(ctx, 5*time.Second)
		version, err := exec.CommandContext(check, hostPath, "--version").Output()
		stop()
		if err != nil || strings.TrimSpace(string(version)) != gameVersion {
			return errors.New("Game host and account service versions differ. Install the matching server bundle.")
		}
	}
	childCtx, abort := context.WithCancel(context.Background())
	defer abort()
	cmd := exec.CommandContext(childCtx, hostPath, "--account-pipe")
	if !persistentCharacters {
		cmd.Args = append(cmd.Args, "--domination")
	}
	separateCampaign(cmd)
	if cfg.runtime.active() {
		cmd.Args = append(cmd.Args, "--runtime-stats")
	}
	in, err := cmd.StdinPipe()
	if err != nil {
		return err
	}
	defer in.Close()
	out, err := cmd.StdoutPipe()
	if err != nil {
		return err
	}
	cmd.Stderr = os.Stderr
	if err := cmd.Start(); err != nil {
		return errors.New("Could not launch the native " + gameTitle + " host beside the account service.")
	}
	// Read all queued progress before Wait closes the pipe. Closing stdin
	// also ends the campaign if the service is forcibly terminated.
	stream := bufio.NewReaderSize(out, maxLine)
	startup := time.AfterFunc(45*time.Second, abort)
	stopStartup := context.AfterFunc(ctx, abort)
	ready, err := readLine(stream)
	startup.Stop()
	stopStartup()
	port, ok := strings.CutPrefix(ready, "READY ")
	num, parseErr := strconv.ParseUint(port, 10, 16)
	if err != nil || !ok || parseErr != nil || num == 0 {
		abort()
		_ = cmd.Wait()
		return errors.New("The private " + gameTitle + " host could not load the world.")
	}
	game := newCampaign(in, &profileStore{dir: cfg.profileDir, clientID: cfg.discord.clientID})
	if !persistentCharacters {
		game.limit = dominationLimit
	}
	game.runtime, err = startRecorder(cfg.runtime, cfg.profileDir)
	if err != nil {
		abort()
		_ = cmd.Wait()
		return err
	}
	defer game.runtime.close()
	game.operations = output
	if game.runtime != nil {
		// No synchronous terminal output from the private pipe reader.
		game.operations = io.Discard
	}
	finished := make(chan error, 1)
	drained := make(chan struct{})
	// Give a healthy child time to finish its simulation tick and flush saves.
	// This deadline also bounds a drain when a pending issue or pipe is stuck.
	stopDrain := context.AfterFunc(ctx, func() {
		select {
		case <-drained:
		case <-time.After(8 * time.Second):
			abort()
		}
	})
	defer stopDrain()
	h := accountHost{online: game.online.Load, config: cfg, party: p, gameAddr: net.JoinHostPort(loopback, port), issue: game.issue}
	h.issueVerified = game.issueVerified
	if !persistentCharacters && cfg.serverKey != nil {
		identities, err := openIdentities(cfg.profileDir)
		if err != nil {
			abort()
			_ = cmd.Wait()
			return err
		}
		defer identities.Close()
		// The primary child owns the rotation and feeds the live monitor.
		h.identities = identities
		cfg.awards, _ = identities.(interface{ official(string, string) error })
		game.awards = cfg.awards
		h.domination = &h
		eden, closeEden, startErr := startCompetitive(ctx, hostPath, cfg, p, cancel, "--featured")
		if startErr != nil {
			abort()
			_ = cmd.Wait()
			return startErr
		}
		defer closeEden()
		eden.identities = identities
		h.eden = eden
	}
	if !persistentCharacters && (cfg.runtime.log || cfg.runtime.trace) {
		h.recorder = game.runtime
	}
	if cfg.serverKey != nil {
		if persistentCharacters {
			fmt.Fprintf(output, "%s multiplayer ready on TCP %d. Discord required. Five player slots.\n", gameTitle, p.address.Port())
			fmt.Fprintln(output, "Leave this window open. Press Ctrl+C to stop. Class and XP save automatically.")
		} else {
			fmt.Fprintf(output, "%s multiplayer ready on TCP %d. Discord required. Domination %d / %s 24/7 %d.\n", gameTitle, p.address.Port(), dominationLimit, h.eden.config.featuredMap, dominationLimit)
		}
	} else {
		fmt.Fprintf(output, "Dangerous Cavern account host listening=%s invite=%s\nlocal_invite=%s\n", p.address, p.invite(cfg.advertise)+cfg.loginHint(), p.invite(cfg.bind)+cfg.loginHint())
		fmt.Fprintln(output, "Send only the first invite privately. Press Ctrl+C to end the campaign.")
	}
	if when := game.lastPlayer(); !when.IsZero() {
		fmt.Fprintf(output, "Most recent player activity %s UTC\n", when.UTC().Format("2006-01-02 15:04:05"))
	}
	game.runtime.send("started", 0, nil)
	go func() {
		err := game.readEvents(stream)
		if !errors.Is(err, io.EOF) {
			abort()
		}
		waitErr := cmd.Wait()
		close(drained)
		cancel()
		if errors.Is(err, io.EOF) && waitErr != nil {
			err = waitErr
		}
		finished <- err
	}()
	connectionLimit := 20
	if h.domination != nil {
		connectionLimit = 96
	}
	err = serve(ctx, tls.NewListener(listener, tlsCfg), cfg.allows, connectionLimit, func(c net.Conn) { h.handle(ctx, c) })
	cancel()
	stopErr := game.stop()
	in.Close()
	eventsErr := <-finished
	if stopErr == nil && game.stopped.Load() && errors.Is(eventsErr, io.EOF) && parent.Err() != nil {
		game.runtime.send("stopped", 0, nil)
	} else {
		game.runtime.send("failed", 0, nil)
	}
	if errors.Is(eventsErr, errAccountData) {
		return eventsErr
	}
	if parent.Err() != nil && (stopErr != nil || !game.stopped.Load() || !errors.Is(eventsErr, io.EOF)) {
		return errors.New("The private campaign did not confirm a complete save before shutdown.")
	}
	if err == nil && parent.Err() == nil {
		return errors.New("The private campaign ended unexpectedly. Start the host again for a new session.")
	}
	return err
}
