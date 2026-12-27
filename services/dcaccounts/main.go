// One account helper runs per hosted game or joined client. OAuth tokens stay in memory.
package main

import (
	"bufio"
	"context"
	"crypto/sha256"
	"errors"
	"flag"
	"fmt"
	"io"
	"net"
	"net/netip"
	"os"
	"os/signal"
	"path/filepath"
	"strings"
	"syscall"
	"time"
)

// The Release build supplies the same version for client, host and bridge.
var gameVersion = "development"

func parseHost(args []string) (hostConfig, error) {
	var c hostConfig
	f := flag.NewFlagSet("host", flag.ContinueOnError)
	f.SetOutput(io.Discard)
	bind := f.String("bind", loopback, "IPv4 interface")
	advertised := f.String("advertise", "", "friend-facing IPv4")
	allow := f.String("allow", "", "optional friend's IPv4")
	port := f.Uint("port", defaultPort, "TCP port")
	applicationID := os.Getenv("BIRCH_DISCORD_CLIENT_ID")
	if applicationID == "" {
		applicationID = defaultDiscordID
	}
	id := f.String("client-id", applicationID, "public application ID")
	f.StringVar(&c.profileDir, "profile-dir", "", "private persistent server directory")
	f.BoolVar(&c.discordOnly, "discord-only", false, "require Discord")
	if err := f.Parse(args); err != nil || f.NArg() != 0 || *port > 65535 {
		return c, errors.New("Invalid account host options. Run with --help.")
	}
	if *advertised == "" {
		*advertised = *bind
	}
	c.bind, _ = netip.ParseAddr(*bind)
	c.advertise, _ = netip.ParseAddr(*advertised)
	c.allow, _ = netip.ParseAddr(*allow)
	if !validIP(c.bind) || !validIP(c.advertise) || (*allow != "" && !validIP(c.allow)) || c.bind.IsLoopback() != c.advertise.IsLoopback() {
		return c, errors.New("Check the numeric IPv4 addresses for the account host.")
	}
	if (*id != "" && !validDiscordID(*id)) || (*id == "" && c.discordOnly) {
		return c, errors.New("Set --client-id to the public Discord application ID.")
	}
	c.discord.clientID = *id
	if c.profileDir == "" {
		root, err := os.UserConfigDir()
		if err != nil {
			return c, errors.New("Choose a private account folder with --profile-dir.")
		}
		c.profileDir = filepath.Join(root, "Birch", gameFolder, "Server")
	}
	c.port = uint16(*port)
	return c, nil
}

func (p *party) requestTicket(ctx context.Context, mode, name string, open func(string) error) (string, error) {
	login := mode == "profile" && !persistentCharacters && p.key == "server"
	if login {
		mode = "domination"
	}
	prefix := ""
	if (mode == "domination" || mode == "eden") && !persistentCharacters && p.key == "server" {
		prefix = "DOM "
		if mode == "eden" {
			prefix = "EDEN "
		}
		mode = "discord"
	}
	if (mode != "discord" && mode != "guest") || !validName(name) {
		return "", errInvite
	}
	conn, err := p.dial(ctx)
	if err != nil {
		return "", err
	}
	defer conn.Close()
	stop := context.AfterFunc(ctx, func() { conn.Close() })
	defer stop()
	conn.SetDeadline(time.Now().Add(handshakeTimeout))
	op := mode
	if p.key == "server" && mode == "discord" {
		op += "@" + gameVersion
		if login {
			op = "login@" + gameVersion
		} else if prefix != "" && !persistentCharacters {
			if token := loadSession(p.pin); len(token) == 43 {
				op = "resume@" + gameVersion
				name = token
				mode = "resume"
			}
		}
	}
	if _, err = fmt.Fprintln(conn, prefix+op, p.key, name); err != nil {
		return "", errConnect
	}
	r := bufio.NewReaderSize(conn, maxLine)
	line, err := readLine(r)
	if err != nil {
		return "", errInvite
	}
	if version, ok := strings.CutPrefix(line, "VERSION "); ok && p.key == "server" && feedbackVersion.MatchString(version) {
		return "", fmt.Errorf("Wrong client version. Client %s. Server %s. Check for updates on itch.io.", gameVersion, version)
	}
	if line == "FULL" {
		return "", errors.New("The server is full. All player slots are occupied.")
	}
	if mode == "discord" {
		if line == "DISABLED" {
			return "", errors.New("This host has no Discord application ID. Join as a guest.")
		}
		parts := strings.Split(line, " ")
		if len(parts) != 3 || parts[0] != "AUTH" || !validDiscordID(parts[1]) || (p.key == "server" && parts[1] != defaultDiscordID) {
			return "", errProtocol
		}
		challenge, err := rawURL.DecodeString(parts[2])
		if err != nil || len(challenge) != sha256.Size {
			return "", errProtocol
		}
		conn.SetDeadline(time.Now().Add(loginTimeout))
		code, err := browserCode(ctx, parts[1], parts[2], open)
		if err != nil {
			return "", err
		}
		conn.SetDeadline(time.Now().Add(15 * time.Second))
		if _, err = fmt.Fprintln(conn, "CODE", code); err != nil {
			return "", errConnect
		}
		line, err = readLine(r)
		if err != nil {
			return "", errConnect
		}
	}
	if login && strings.HasPrefix(line, "SESSION ") && len(line) == 51 {
		// A server predating profile pictures closes the stream after SESSION.
		return profileSession(line[8:], r), nil
	}
	if line == "SIGNEDOUT" {
		return "", errors.New("Session expired. Sign in from Level.")
	}
	switch line {
	case "NAME_INVALID":
		return "", errInvalidUsername
	case "NAME_TAKEN":
		return "", errTakenUsername
	case "ACCOUNT_UNAVAILABLE":
		return "", errors.New("Bit Titan accounts are unavailable. Try again later.")
	case "DENIED":
		return "", errors.New("This host requires Discord. Choose Join with Discord.")
	case "REJECTED":
		return "", errors.New("Discord could not verify this account. Check the host's app settings.")
	case "PROFILE":
		return "", errors.New("The server could not load your character. Ask the host to check the save folder.")
	case "BUSY":
		return "", errors.New("Already connected or reconnecting. Wait 15 seconds and try again.")
	}
	ticket, ok := strings.CutPrefix(line, "TICKET ")
	if p.key == "server" {
		number, grant, found := strings.Cut(ticket, " ")
		raw, err := rawURL.DecodeString(grant)
		if !found || err != nil || len(raw) != 32 {
			return "", errProtocol
		}
		ticket, p.key = number, grant
	}
	if !ok || !validTicket(ticket) {
		return "", errProtocol
	}
	return ticket, nil
}

// Keep this private listener alive across the game's own resume attempts.
// It cannot create a session. The campaign independently verifies every
// one-use admission ticket and every rotating resume proof.
func (p party) tunnel(ctx context.Context, local net.Conn) { p.tunnelMode(ctx, local, "") }
func (p party) tunnelMode(ctx context.Context, local net.Conn, prefix string) {
	var number uint64
	var source io.Reader = local
	if relayTrace() != nil {
		local.SetReadDeadline(time.Now().Add(handshakeTimeout))
		buffer := bufio.NewReaderSize(local, maxLine)
		number = connectionNumber(buffer)
		source = buffer
		local.SetReadDeadline(time.Time{})
	}
	traceRelay("join-relay", number, "attempt")
	conn, err := p.dial(ctx)
	if err != nil {
		traceRelay("join-relay", number, "dial-failed")
		return
	}
	defer conn.Close()
	conn.SetWriteDeadline(time.Now().Add(handshakeTimeout))
	if _, err = fmt.Fprintln(conn, prefix+"PLAY", p.key); err != nil {
		traceRelay("join-relay", number, "play-write-failed")
		return
	}
	conn.SetWriteDeadline(time.Time{})
	relay(local, source, conn, "join-relay", number, nil)
}

func runJoin(ctx context.Context, input io.Reader, output io.Writer) error {
	r := bufio.NewReaderSize(input, maxLine)
	line, err := readLine(r)
	if err != nil {
		return errInvite
	}
	mode, rest, _ := strings.Cut(line, " ")
	uri, name, _ := strings.Cut(rest, " ")
	prefix := ""
	room := uri
	if (uri == "domination" || uri == "eden") && !persistentCharacters {
		prefix = "DOM "
		if uri == "eden" {
			prefix = "EDEN "
		}
		uri = "server"
	}
	var p party
	if uri == "server" {
		if mode != "discord@"+gameVersion {
			return errors.New("Game and account helper versions differ. Update the full game on itch.io.")
		}
		mode = "discord"
		if prefix != "" {
			mode = room
		}
		p, err = multiplayerEndpoint(ctx)
	} else {
		p, err = parseParty(uri)
	}
	if err != nil {
		return err
	}
	ctx, cancel := context.WithCancel(ctx)
	defer cancel()
	go func() { r.ReadByte(); cancel() }() // The game owns this helper through stdin.
	ticket, err := p.requestTicket(ctx, mode, name, func(url string) error {
		_, err := fmt.Fprintln(output, "OPEN", url)
		return err
	})
	if uri == "server" && errors.Is(err, errInvite) {
		return errConnect
	}
	if err != nil {
		return err
	}
	listener, err := net.Listen("tcp4", loopback+":0")
	if err != nil {
		return errors.New("Could not open the local game connection.")
	}
	defer listener.Close()
	if _, err := fmt.Fprintf(output, "READY birch-invite://v1/%s/%s\n", listener.Addr(), ticket); err != nil {
		return errProtocol
	}
	return serve(ctx, listener, nil, 4, func(c net.Conn) { p.tunnelMode(ctx, c, prefix) })
}

func main() {
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	args := os.Args[1:]
	if len(args) == 1 && args[0] == "profile" && !persistentCharacters {
		profileClient(ctx)
		return
	}
	if len(args) == 1 && args[0] == "--version" {
		fmt.Println(gameVersion)
		return
	}
	if (len(args) == 1 || len(args) == 2) && (args[0] == "status" || !persistentCharacters && (args[0] == "domination-status" || args[0] == "eden-status" || args[0] == "featured-status")) {
		client := ""
		if len(args) == 2 {
			client = args[1]
			if client != gameVersion {
				fmt.Println("HELPER", gameVersion)
				return
			}
		}
		fmt.Println(serverStatus(ctx, client, args[0]))
		return
	}
	if persistentCharacters && len(args) == 1 && args[0] == "presence" {
		runPresence(ctx, os.Stdin)
		return
	}
	if len(args) == 1 && args[0] == "feedback" {
		fmt.Println(runFeedback(ctx, os.Stdin, multiplayerEndpoint))
		return
	}
	if len(args) == 1 && args[0] == "join" {
		if err := runJoin(ctx, os.Stdin, os.Stdout); err != nil {
			fmt.Fprintln(os.Stdout, "ERROR", err)
			os.Exit(1)
		}
		return
	}
	if len(args) == 0 || args[0] == "--help" || (len(args) == 2 && args[1] == "--help") {
		fmt.Println(gameTitle + " multiplayer")
		fmt.Println(gameExecutable + "_accounts setup [--address HOST:PORT] [--profile-dir DIR] [--config FILE]")
		fmt.Println(gameExecutable + "_accounts server [--headless | --headed] [--log] [--trace] [--profile-dir DIR] [--config FILE]")
		if !persistentCharacters {
			fmt.Println("Use server --featured olympus|eden|downtown|basin|fissure for 24/7. Defaults to Olympus.")
		}
		fmt.Println(gameExecutable + "_accounts monitor [--profile-dir DIR | --follow FILE] [--once] [--plain]")
		fmt.Println("Headless by default. --log records changes. --trace writes one sample per second to runtime/trace.jsonl.")
		fmt.Println("Ctrl+C stops a server. Ctrl+C in a separate monitor only closes the display.")
		fmt.Printf("See the hosting guide for setup, TCP %d and Discord.\n", defaultPort)
		return
	}
	if args[0] == "monitor" || args[0] == "server" || args[0] == "setup" {
		var err error
		if args[0] == "monitor" {
			err = runMonitor(ctx, args[1:], os.Stdout)
		} else {
			err = multiplayerCommand(ctx, args)
		}
		if err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		return
	}
	if args[0] != "host" || !persistentCharacters {
		fmt.Fprintln(os.Stderr, "Expected server. See --help.")
		os.Exit(2)
	}
	cfg, err := parseHost(args[1:])
	if err == nil {
		if cfg.discord.clientID == "" {
			fmt.Fprintln(os.Stderr, "Guest access only. Set --client-id to enable Discord.")
		}
		err = runHost(ctx, cfg, os.Stdout)
	}
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
