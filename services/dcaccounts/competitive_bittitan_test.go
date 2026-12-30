//go:build bittitan

package main

import (
	"bufio"
	"context"
	"crypto/ed25519"
	"crypto/tls"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"sync/atomic"
	"testing"
	"time"

	"birch.local/dcaccounts/internal/accounts"
	"birch.local/dcaccounts/internal/matchmaking"
)

func TestDiscordFirstWithoutRoom(t *testing.T) {
	// Run production helper and gateway over pinned TLS with the real local
	// browser callback. The provider's two HTTP responses are fixtures.
	store := testRegistry(t, t.TempDir())
	users := accounts.New(store, nil)
	if _, _, err := users.Confirm(t.Context(), "1", "Falcon"); err != nil {
		t.Fatal(err)
	}
	var verifications atomic.Int32
	provider := discordProvider{clientID: defaultDiscordID, transport: discordRoundTrip(func(r *http.Request) (*http.Response, error) {
		if r.Method == "POST" {
			return discordReply(200, discordTestToken), nil
		}
		verifications.Add(1)
		return discordReply(200, fmt.Sprintf(`{"id":"%s","username":"discord_name"}`, discordTestUser)), nil
	})}
	_, key, err := ed25519.GenerateKey(nil)
	if err != nil {
		t.Fatal(err)
	}
	h := &accountHost{users: users, rooms: &matchmaking.Directory[*accountHost]{}, config: hostConfig{serverKey: key, discord: provider, discordOnly: true}}
	p := startParty(t, h)
	open := func(raw string) error {
		link, err := url.Parse(raw)
		if err != nil {
			return err
		}
		q := url.Values{"code": {discordTestCode}, "state": {link.Query().Get("state")}}
		response, err := http.Get(discordRedirectURI + "?" + q.Encode())
		if err != nil {
			return err
		}
		defer response.Body.Close()
		if response.StatusCode != 200 {
			return errProtocol
		}
		return nil
	}
	prompts := []string{"NAME_REQUIRED", "NAME_TAKEN", "NAME_INVALID"}
	names := []string{"FALCON", "not valid", "All_Clear"}
	chosen := 0
	choose := func(prompt string) (string, error) {
		if chosen >= len(names) || prompt != prompts[chosen] {
			return "", errProtocol
		}
		chosen++
		return names[chosen-1], nil
	}
	for i := 1; i <= 2; i++ {
		record, err := p.requestCredentials(t.Context(), "profile", "", open, choose)
		if err != nil {
			t.Fatal(err)
		}
		token, _, _ := strings.Cut(record, " ")
		id, name, err := users.Session(token)
		if err != nil || id != "2" || name != "All_Clear" || chosen != 3 || int(verifications.Load()) != i {
			t.Fatal("wrong sign-in path", err)
		}
	}
}

func TestPinnedLocalHealth(t *testing.T) {
	_, key, err := ed25519.GenerateKey(nil)
	if err != nil {
		t.Fatal(err)
	}
	cfg := hostConfig{serverKey: key, featuredMap: "olympus"}
	rooms := &matchmaking.Directory[*accountHost]{}
	p := startParty(t, &accountHost{config: cfg, rooms: rooms})
	file := filepath.Join(t.TempDir(), publicSettings)
	write := func(pin string) {
		settings := serverConfig{Address: fmt.Sprintf("unresolvable.invalid:%d", p.address.Port()), ClientID: defaultDiscordID, Fingerprint: pin}
		data, err := json.Marshal(settings)
		if err != nil || os.WriteFile(file, data, 0600) != nil {
			t.Fatal("cannot prepare test config")
		}
	}
	write(rawURL.EncodeToString(p.pin[:]))
	check := func(room, want string, healthy bool) {
		t.Helper()
		got, ok := statusCommand(t.Context(), []string{room, gameVersion, "--local", "--config", file})
		if ok != healthy || got != want || strings.Contains(got, "unresolvable") {
			t.Fatalf("%s: %q %v, want %q %v", room, got, ok, want, healthy)
		}
	}
	ready := "READY " + gameExecutable + " " + gameVersion
	check("gateway-status", ready, true)
	check("domination-status", "OFFLINE "+p.address.String(), false)
	check("assault-status", "OFFLINE "+p.address.String(), false)
	rooms.Set(matchmaking.Assault, &accountHost{config: cfg, online: func() int32 { return 3 }})
	check("assault-status", "ONLINE "+p.address.String()+" 3 12", true)
	check("domination-status", "OFFLINE "+p.address.String(), false)
	rooms.Set(matchmaking.Featured, &accountHost{config: cfg, online: func() int32 { return 2 }})
	check("featured-status", "ONLINE "+p.address.String()+" 2 32 olympus", true)
	check("gateway-status", ready, true)
	write(randomString(32))
	check("gateway-status", "OFFLINE", false)
	check("featured-status", "OFFLINE "+p.address.String(), false)
}

func TestNativeRewardIdentityAcrossReaderRestarts(t *testing.T) {
	store, id := testCareer(t)
	replay := func(message string) error {
		c := newCampaign(io.Discard, newTestProfiles(t))
		c.awards = accounts.New(store, nil)
		return c.readEvents(bufio.NewReader(strings.NewReader(message)))
	}
	award := "REWARD " + id + " 1 1 0 1\n"
	for _, bad := range []string{award, "INSTANCE 0\n" + award, strings.Repeat("INSTANCE "+strings.Repeat("1", 32)+"\n", 2) + award} {
		if !errors.Is(replay(bad), errProtocol) {
			t.Fatal("accepted missing, malformed or repeated room identity")
		}
	}
	for _, id := range []string{"a", "a", "b"} {
		if e := replay("INSTANCE " + strings.Repeat(id, 32) + "\n" + award); !errors.Is(e, io.EOF) {
			t.Fatal(e)
		}
	}
	c, err := store.ReadCareer(id)
	if err != nil || c.XP != 800 || c.Guns[0] != 800 {
		t.Fatal("expected one award per room instance", err)
	}
}

func TestRoomSupervisorIsolation(t *testing.T) {
	store, id := testCareer(t)
	ctx, cancel := context.WithTimeout(t.Context(), 10*time.Second)
	defer cancel()
	rooms := &matchmaking.Directory[*accountHost]{}
	users := accounts.New(store, rooms.NameInUse)
	token, err := users.IssueSession(id)
	if err != nil {
		t.Fatal(err)
	}
	cfg := hostConfig{profileDir: t.TempDir(), awards: users}
	p := party{key: "server"}
	exe := os.Getenv("BITTITAN_TEST_NATIVE_HOST")
	launch := func(mode string) (*accountHost, func() error, error) {
		if exe != "" {
			return startCompetitive(ctx, exe, cfg, p, nil, mode)
		}
		exited := make(chan struct{})
		room := &accountHost{exited: exited, online: func() int32 { return 0 }, nameInUse: func(context.Context, string) (bool, error) { return false, nil }}
		return room, func() error {
			select {
			case <-exited:
			default:
				close(exited)
			}
			return nil
		}, nil
	}
	sibling, stopSibling, err := launch("--featured")
	if err != nil {
		t.Fatal(err)
	}
	defer stopSibling()
	rooms.Set(matchmaking.Featured, sibling)
	grant := sibling.access.issue()
	// Fail one launch, close the next instance without stopping the gateway,
	// then allow a second healthy process into the rotation.
	started := make(chan func() error, 2)
	finished := make(chan error, 1)
	attempt := 0
	go func() {
		finished <- supervise(ctx, rooms, matchmaking.Domination, func() (*accountHost, func() error, error) {
			attempt++
			if attempt == 1 {
				return nil, nil, errProtocol
			}
			room, stop, err := launch("--domination")
			if err == nil {
				started <- stop
			}
			return room, stop, err
		}, time.Millisecond)
	}()
	await := func(previous *accountHost) (*accountHost, func() error) {
		t.Helper()
		var stop func() error
		select {
		case stop = <-started:
		case <-ctx.Done():
			t.Fatal("supervisor did not start room")
		}
		for ctx.Err() == nil {
			if next := rooms.Current(matchmaking.Domination); next != nil && next != previous {
				return next, stop
			}
			time.Sleep(time.Millisecond)
		}
		t.Fatal(ctx.Err())
		return nil, nil
	}
	first, closeFirst := await(nil)
	oldGrant := first.access.issue()
	if err = closeFirst(); err != nil {
		t.Fatal(err)
	}
	second, _ := await(first)
	if second.access.acquire(oldGrant) != nil {
		t.Fatal("resumed into replacement room")
	}
	if rooms.Current(matchmaking.Featured) != sibling || sibling.access.acquire(grant) == nil {
		t.Fatal("sibling or grants lost")
	}
	if current, _, err := users.Session(token); err != nil || current != id {
		t.Fatal("lost account session", err)
	}
	cancel()
	if err = <-finished; err != nil || rooms.Current(matchmaking.Domination) != nil {
		t.Fatal("shutdown", err)
	}
}

// Exercise real private room processes and the production Go gateway. The
// verified identities are fixtures. Restart keeps the same installation and
// key. The separate fresh-install test covers a new fingerprint.
func TestGatewayRestartRetainsCareerReleasesNames(t *testing.T) {
	t.Run("default", func(t *testing.T) { verifyGatewayRestart(t, "") })
	t.Run("optional", func(t *testing.T) { verifyGatewayRestart(t, "eden") })
}

func verifyGatewayRestart(t *testing.T, featured string) {
	exe := os.Getenv("BITTITAN_TEST_NATIVE_HOST")
	if exe == "" {
		t.Skip("Set BITTITAN_TEST_NATIVE_HOST to the Release host")
	}
	dir := t.TempDir()
	store := testRegistry(t, dir)
	users := accounts.New(store, nil)
	seed := func(subject, name string) (string, string) {
		id, _, e := users.Confirm(t.Context(), subject, name)
		if e != nil {
			t.Fatal(e)
		}
		token, e := users.IssueSession(id)
		if e != nil {
			t.Fatal(e)
		}
		return id, token
	}
	pilot, token := seed("7", "Falcon")
	other, second := seed("8", "Finch")
	if err := store.Close(); err != nil {
		t.Fatal(err)
	}
	_, key, err := ed25519.GenerateKey(nil)
	if err != nil {
		t.Fatal(err)
	}
	tlsCfg, pin, err := serverTLS(key)
	if err != nil {
		t.Fatal(err)
	}
	cfg := hostConfig{profileDir: dir, serverKey: key, discordOnly: true, featuredMap: featured}
	start := func() (party, func()) {
		listener, err := tls.Listen("tcp4", loopback+":0", tlsCfg)
		if err != nil {
			t.Fatal(err)
		}
		p := party{address: listener.Addr().(*net.TCPAddr).AddrPort(), key: "server", pin: pin}
		ctx, cancel := context.WithCancel(t.Context())
		done := make(chan error, 1)
		go func() { done <- runCompetitive(ctx, listener, exe, cfg, p, io.Discard) }()
		stop := func() {
			cancel()
			select {
			case err := <-done:
				if err != nil {
					t.Fatal(err)
				}
			case <-time.After(12 * time.Second):
				t.Fatal("gateway did not drain")
			}
		}
		settings := serverConfig{Address: p.address.String(), ClientID: defaultDiscordID, Fingerprint: rawURL.EncodeToString(pin[:])}
		timeout := time.Now().Add(45 * time.Second)
		statuses := []string{"domination-status", "assault-status"}
		if featured != "" {
			statuses = append(statuses, "featured-status")
		}
		for _, which := range statuses {
			for !strings.HasPrefix(queryStatusFor(ctx, settings, dir, gameVersion, which), "ONLINE ") {
				if time.Now().After(timeout) {
					stop()
					t.Fatalf("%s did not recover", which)
				}
				time.Sleep(20 * time.Millisecond)
			}
		}
		if featured == "" && strings.HasPrefix(queryStatusFor(ctx, settings, dir, gameVersion, "featured-status"), "ONLINE ") {
			stop()
			t.Fatal("featured room started by default")
		}
		return p, stop
	}
	p, stop := start()
	request := func(line string) string {
		t.Helper()
		conn, err := p.dial(t.Context())
		if err != nil {
			t.Fatal(err)
		}
		defer conn.Close()
		conn.SetDeadline(time.Now().Add(5 * time.Second))
		if _, err = fmt.Fprintln(conn, line); err != nil {
			t.Fatal(err)
		}
		response, err := readLine(bufio.NewReader(conn))
		if err != nil {
			t.Fatal(err)
		}
		return response
	}
	profile := func(id, token, action string) string {
		return request("USER PROFILE " + token + " ACCOUNT " + id + " " + action)
	}
	ticket := func(route string) string {
		got := request(route + " resume@" + gameVersion + " server " + token + " " + pilot)
		fields := strings.Fields(got)
		if len(fields) != 3 || fields[0] != "TICKET" || !validTicket(fields[1]) {
			t.Fatalf("%s failed to issue a ticket", route)
		}
		return fields[2]
	}
	if !strings.Contains(profile(pilot, token, "SAVE 1 0 3829 Sticky"), " 1 3829 Sticky|") {
		t.Fatal("initial class not saved")
	}
	grant := ticket("DOM")
	ticket("ASSAULT")
	if featured != "" {
		ticket("EDEN")
	}
	if !strings.Contains(profile(pilot, token, "RENAME Nova"), " Nova ") {
		t.Fatal("rename failed")
	}
	if profile(other, second, "RENAME FALCON") != "NAME_TAKEN" {
		t.Fatal("pending tickets lost reservation")
	}
	stop()

	p, stop = start()
	defer stop()
	if got := profile(pilot, token, "GET"); !strings.Contains(got, " Nova ") || !strings.Contains(got, " 1 3829 Sticky|") {
		t.Fatal("career or session lost across restart")
	}
	if got := profile(other, second, "RENAME FALCON"); !strings.Contains(got, " FALCON ") {
		t.Fatal("name not released after both rooms exited")
	}
	old, err := p.dial(t.Context())
	if err != nil {
		t.Fatal(err)
	}
	defer old.Close()
	old.SetDeadline(time.Now().Add(3 * time.Second))
	fmt.Fprintln(old, "DOM PLAY", grant)
	if _, err = readLine(bufio.NewReader(old)); !errors.Is(err, io.EOF) {
		t.Fatal("old tunnel survived gateway restart", err)
	}
	ticket("DOM")
	ticket("ASSAULT")
	if featured != "" {
		ticket("EDEN")
	}
}
