package main

import (
	"bufio"
	"context"
	"errors"
	"flag"
	"fmt"
	"io"
	"net/netip"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"time"
)

func serverPaths() (string, string, error) {
	root, err := os.UserConfigDir()
	exe, exeErr := os.Executable()
	if exeErr != nil {
		return "", "", errors.New("Cannot find the multiplayer configuration.")
	}
	dir := ""
	if err == nil {
		dir = filepath.Join(root, "Birch", gameFolder, "Server")
	}
	return dir, filepath.Join(filepath.Dir(exe), publicSettings), nil
}

func statusCommand(ctx context.Context, args []string) (string, bool) {
	room := args[0]
	args = args[1:]
	client := ""
	if len(args) > 0 && !strings.HasPrefix(args[0], "-") {
		client, args = args[0], args[1:]
		if client != gameVersion {
			return "HELPER " + gameVersion, false
		}
	}
	dir, path, err := serverPaths()
	if err != nil {
		return "OFFLINE", false
	}
	flags := flag.NewFlagSet(room, flag.ContinueOnError)
	flags.SetOutput(io.Discard)
	local := flags.Bool("local", false, "probe the gateway on loopback")
	flags.StringVar(&path, "config", path, "public settings")
	if flags.Parse(args) != nil || flags.NArg() != 0 {
		return "OFFLINE", false
	}
	cfg, err := loadServerConfig(path)
	if err != nil {
		return "OFFLINE", false
	}
	if *local {
		// A pod need not resolve the advertised name or have a public route.
		// Keep the configured port, Discord application and TLS fingerprint.
		cfg.Address = netip.AddrPortFrom(netip.MustParseAddr(loopback), cfg.port()).String()
		client = gameVersion
	}
	if room == "gateway-status" {
		return queryGateway(ctx, cfg, dir)
	}
	result := queryStatusFor(ctx, cfg, dir, client, room)
	return result, strings.HasPrefix(result, "ONLINE ")
}

func (cfg serverConfig) clientParty(addr netip.AddrPort) party {
	p := party{address: addr, pin: cfg.pin(), key: "server"}
	if !persistentCharacters && cfg.Address == defaultServerAddress && !addr.Addr().IsPrivate() && !addr.Addr().IsLoopback() {
		p.localHost = "patelserver.local"
	}
	return p
}

func queryGateway(ctx context.Context, cfg serverConfig, dir string) (string, bool) {
	ctx, cancel := context.WithTimeout(ctx, 4*time.Second)
	defer cancel()
	addr, err := cfg.resolve(ctx, dir)
	if err != nil {
		return "OFFLINE", false
	}
	conn, err := cfg.clientParty(addr).dial(ctx)
	if err != nil {
		return "OFFLINE", false
	}
	defer conn.Close()
	deadline, _ := ctx.Deadline()
	conn.SetDeadline(deadline)
	if _, err = io.WriteString(conn, "GATEWAY STATUS\n"); err != nil {
		return "OFFLINE", false
	}
	reply, err := readLine(bufio.NewReaderSize(conn, maxLine))
	if err != nil || reply != "READY "+gameExecutable+" "+gameVersion {
		return "OFFLINE", false
	}
	return reply, true
}

func queryStatus(ctx context.Context, cfg serverConfig, dir string) string {
	return queryStatusFor(ctx, cfg, dir, gameVersion, "status")
}

func queryStatusFor(ctx context.Context, cfg serverConfig, dir, client string, room string) string {
	request := "STATUS\n"
	limit := playerLimit
	featured := (room == "featured-status" || room == "eden-status") && !persistentCharacters
	if featured {
		request = "EDEN STATUS\n"
		limit = dominationLimit
	} else if room == "assault-status" && !persistentCharacters {
		request = "ASSAULT STATUS\n"
		limit = assaultLimit
	} else if room == "domination-status" && !persistentCharacters {
		request = "DOM STATUS\n"
		limit = dominationLimit
	}
	offline := "OFFLINE " + cfg.Address
	ctx, cancel := context.WithTimeout(ctx, 4*time.Second)
	defer cancel()
	addr, err := cfg.resolve(ctx, dir)
	if err != nil {
		return offline
	}
	conn, err := cfg.clientParty(addr).dial(ctx)
	if err != nil {
		return offline
	}
	defer conn.Close()
	deadline, _ := ctx.Deadline()
	conn.SetDeadline(deadline)
	if _, err = io.WriteString(conn, request); err != nil {
		return offline
	}
	r := bufio.NewReaderSize(conn, maxLine)
	line, err := readLine(r)
	fields := strings.Split(line, " ")
	// The generic probe also understands older five-seat server bundles.
	if !persistentCharacters && room == "status" && len(fields) == 3 && fields[2] == strconv.Itoa(dominationLimit) {
		limit = dominationLimit
	}
	if err != nil || len(fields) != 3 || fields[0] != "ONLINE" || fields[2] != strconv.Itoa(limit) {
		return offline
	}
	n, err := strconv.ParseUint(fields[1], 10, 8)
	if err != nil || n > uint64(limit) {
		return offline
	}
	if client != "" {
		if _, err := r.Peek(1); errors.Is(err, io.EOF) {
			return "MISMATCH " + cfg.Address + " legacy"
		}
		versionLine, err := readLine(r)
		version, ok := strings.CutPrefix(versionLine, "VERSION ")
		if err != nil || !ok || !feedbackVersion.MatchString(version) {
			return offline
		}
		if version != client {
			return "MISMATCH " + cfg.Address + " " + version
		}
	}
	status := fmt.Sprintf("ONLINE %s %d %d", cfg.Address, n, limit)
	if featured && client != "" {
		line, err := readLine(r)
		if errors.Is(err, io.EOF) {
			// Hosts predating map selection only ran New Eden on this route.
			return status + " eden"
		}
		name, ok := strings.CutPrefix(line, "MAP ")
		if err != nil || !ok || !validFeaturedMap(name) {
			return offline
		}
		status += " " + name
	}
	return status
}

func multiplayerEndpoint(ctx context.Context) (party, error) {
	dir, path, err := serverPaths()
	if err != nil {
		return party{}, err
	}
	config, err := loadServerConfig(path)
	if err != nil {
		return party{}, errors.New("Missing or invalid " + publicSettings + ". Extract the whole game folder and try again.")
	}
	addr, err := config.resolve(ctx, dir)
	if err != nil {
		return party{}, errors.New("Cannot find the multiplayer server. Check your connection and try again.")
	}
	return config.clientParty(addr), nil
}

func validFeaturedMap(name string) bool {
	switch name {
	case "olympus", "downtown", "eden", "basin", "fissure":
		return true
	}
	return false
}

func multiplayerCommand(ctx context.Context, args []string) error {
	dir, path, err := serverPaths()
	if err != nil {
		return err
	}
	flags := flag.NewFlagSet(args[0], flag.ContinueOnError)
	flags.SetOutput(io.Discard)
	flags.StringVar(&dir, "profile-dir", dir, "private host data")
	flags.StringVar(&path, "config", path, "public settings")
	var address string
	var options runtimeConfig
	var headless bool
	var featuredMap string
	if args[0] == "setup" {
		flags.StringVar(&address, "address", "", "host:port")
	} else {
		if !persistentCharacters {
			flags.Func("featured", "opt-in 24/7 map", func(name string) error {
				if !validFeaturedMap(name) {
					return errors.New("unknown featured map")
				}
				featuredMap = name
				return nil
			})
		}
		flags.BoolVar(&headless, "headless", false, "run without a dashboard (default)")
		flags.BoolVar(&options.headed, "headed", false, "show the live server monitor")
		flags.BoolVar(&options.log, "log", false, "write runtime/server.log")
		flags.BoolVar(&options.trace, "trace", false, "write runtime/trace.jsonl")
	}
	if flags.Parse(args[1:]) != nil || flags.NArg() != 0 || dir == "" || path == "" {
		return errors.New("Check the server options in HOSTING.md.")
	}

	if headless && options.headed {
		return errors.New("Choose either --headed or --headless.")
	}
	if args[0] == "setup" {
		_, err := prepareServer(dir, path, address)
		if err == nil {
			fmt.Println("Public multiplayer settings ready. Keep the server data directory private.")
		}
		return err
	}
	cfg, err := loadServerConfig(path)
	if err != nil {
		return errServerConfig
	}
	key, err := cfg.hostKey(dir)
	if err != nil {
		return errors.New("This PC does not have the matching server key. Restore the host backup before starting.")
	}
	bind := netip.IPv4Unspecified()
	if address, err := netip.ParseAddrPort(cfg.Address); err == nil && address.Addr().IsLoopback() {
		bind = address.Addr()
	}
	return runHost(ctx, hostConfig{featuredMap: featuredMap, bind: bind, port: cfg.port(), discordOnly: true, discord: discordProvider{clientID: cfg.ClientID}, profileDir: dir, serverKey: key, runtime: options}, os.Stdout)
}

// Only an authenticated helper can reach the private game socket. Its
// random grant stays in memory across reconnects. The game still checks
// a single-use admission ticket or rotating resume proof on every connection.
type tunnelGrant struct {
	active  int
	expires time.Time
}

type tunnelAccess struct {
	mu     sync.Mutex
	grants map[string]*tunnelGrant
}

func (a *tunnelAccess) issue() string {
	a.mu.Lock()
	defer a.mu.Unlock()
	if a.grants == nil {
		a.grants = make(map[string]*tunnelGrant)
	}
	now := time.Now()
	for key, g := range a.grants {
		if g.active == 0 && !now.Before(g.expires) {
			delete(a.grants, key)
		}
	}
	if len(a.grants) >= 64 {
		return ""
	}
	key := randomString(32)
	a.grants[key] = &tunnelGrant{expires: now.Add(30 * time.Second)}
	return key
}

func (a *tunnelAccess) acquire(key string) func() {
	a.mu.Lock()
	defer a.mu.Unlock()
	g := a.grants[key]
	if g == nil || g.active >= 2 || (g.active == 0 && !time.Now().Before(g.expires)) {
		return nil
	}
	g.active++
	return func() {
		a.mu.Lock()
		defer a.mu.Unlock()
		g.active--
		g.expires = time.Now().Add(20 * time.Second)
	}
}
