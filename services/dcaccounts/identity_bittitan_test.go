//go:build bittitan

package main

import (
	"birch.local/dcaccounts/internal/accounts"
	"birch.local/dcaccounts/internal/matchmaking"
	"bufio"
	"context"
	"database/sql"
	"errors"
	"fmt"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func testRegistry(t *testing.T, dir string) accounts.Store {
	t.Helper()
	s, err := openIdentities(dir)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { s.Close() })
	return s
}

func TestIdentityClaimRace(t *testing.T) {
	s := testRegistry(t, t.TempDir())
	start := make(chan struct{})
	results := make(chan error, 2)
	for i, name := range []string{"Titan", "TITAN"} {
		go func() {
			<-start
			_, _, err := accounts.New(s, nil).Confirm(t.Context(), fmt.Sprint(i+1), name)
			results <- err
		}()
	}
	close(start)
	a, b := <-results, <-results
	if a != nil {
		a, b = b, a
	}
	if a != nil || !errors.Is(b, accounts.ErrNameTaken) {
		t.Fatalf("expected a single winner: %v %v", a, b)
	}
}

func TestIdentityRestartAndRestore(t *testing.T) {
	dir := t.TempDir()
	s := testRegistry(t, dir)
	for _, bad := range []string{"", "AB", "Sky Pilot", "----", "a/b", "éab", "12345678901234567"} {
		if _, _, err := accounts.New(s, nil).Confirm(t.Context(), discordTestUser, bad); !errors.Is(err, accounts.ErrInvalidName) {
			t.Fatalf("%q: %v", bad, err)
		}
	}
	if _, _, err := accounts.New(s, nil).Confirm(t.Context(), "0", "Sky"); err == nil {
		t.Fatal("accepted guest")
	}
	id, name, err := accounts.New(s, nil).Confirm(t.Context(), discordTestUser, "Sky-9")
	if err != nil || name != "Sky-9" || id == discordTestUser || !validDiscordID(id) {
		t.Fatal(id, name, err)
	}
	if err := s.Close(); err != nil {
		t.Fatal(err)
	}
	const file = "bittitan-accounts.sqlite"
	data, err := os.ReadFile(filepath.Join(dir, file))
	if err != nil {
		t.Fatal(err)
	}
	restored := t.TempDir()
	if err = os.WriteFile(filepath.Join(restored, file), data, 0600); err != nil {
		t.Fatal(err)
	}
	for _, root := range []string{dir, restored} {
		db := testRegistry(t, root)
		got, display, err := accounts.New(db, nil).Confirm(t.Context(), discordTestUser, "Different")
		if err != nil || got != id || display != name {
			t.Fatal(got, display, err)
		}
		if _, _, err := accounts.New(db, nil).Confirm(t.Context(), "77", "sky-9"); !errors.Is(err, accounts.ErrNameTaken) {
			t.Fatal(err)
		}
		other, _, err := accounts.New(db, nil).Confirm(t.Context(), "77", "Sky_123456789012")
		if err != nil || other == id {
			t.Fatal(other, err)
		}
	}
}

func TestIdentityRejectsUnknownSchema(t *testing.T) {
	dir := t.TempDir()
	db, err := sql.Open("sqlite3", filepath.Join(dir, "bittitan-accounts.sqlite"))
	if err != nil {
		t.Fatal(err)
	}
	if _, err = db.Exec("PRAGMA user_version = 2"); err != nil {
		t.Fatal(err)
	}
	db.Close()
	if s, err := openIdentities(dir); err == nil {
		s.Close()
		t.Fatal("opened a newer schema")
	}
}

// Exercise the production room dispatch and verification exchange with a fake
// Discord transport. With a Release host, also exercise the native ticket pipe.
func TestIdentityCompetitiveHandoff(t *testing.T) {
	db := testRegistry(t, t.TempDir())
	subject := discordTestUser
	provider := discordProvider{clientID: discordTestApp, transport: discordRoundTrip(func(r *http.Request) (*http.Response, error) {
		if r.Method == "POST" {
			return discordReply(200, discordTestToken), nil
		}
		return discordReply(200, fmt.Sprintf(`{"id":"%s","username":"discord_name"}`, subject)), nil
	})}
	var issued string
	room := func(mode string) *accountHost {
		cfg := hostConfig{profileDir: t.TempDir(), serverKey: []byte{1}, discordOnly: true, discord: provider}
		p := party{key: "server"}
		host := &accountHost{config: cfg, party: p}
		if exe := os.Getenv("BITTITAN_TEST_NATIVE_HOST"); exe != "" {
			var closeRoom func() error
			var err error
			ctx, cancel := context.WithCancel(t.Context())
			t.Cleanup(cancel)
			host, closeRoom, err = startCompetitive(ctx, exe, cfg, p, nil, mode)
			if err != nil {
				t.Fatal(err)
			}
			t.Cleanup(func() {
				if err := closeRoom(); err != nil {
					t.Error(err)
				}
			})
		}
		host.online = func() int32 { return 0 }
		native := host.issue
		host.issue = func(id, name string) (string, error) {
			issued = id + " " + name
			if native != nil {
				return native(id, name)
			}
			return "abc", nil
		}
		return host
	}

	rooms := &matchmaking.Directory[*accountHost]{}
	rooms.Set(matchmaking.Domination, room("--domination"))
	rooms.Set(matchmaking.Featured, room("--featured"))
	h := &accountHost{config: hostConfig{serverKey: []byte{1}, discordOnly: true, discord: provider},
		party: party{key: "server"}, rooms: rooms, users: accounts.New(db, rooms.NameInUse)}
	// Account selection never allocates a ticket. An unconfirmed subject
	// vanishes when this connection closes.
	login := func(want string, steps ...string) string {
		t.Helper()
		client, server := net.Pipe()
		client.SetDeadline(time.Now().Add(8 * time.Second))
		done := make(chan struct{})
		go func() {
			defer close(done)
			defer server.Close()
			h.handle(t.Context(), server)
		}()
		defer func() { client.Close(); <-done }()
		fmt.Fprintf(client, "USER login@%s server\n", gameVersion)
		reader := bufio.NewReader(client)
		if line, err := readLine(reader); err != nil || !strings.HasPrefix(line, "AUTH ") {
			t.Fatal(line, err)
		}
		fmt.Fprintln(client, "CODE", discordTestCode)
		for len(steps) >= 2 {
			if got, e := readLine(reader); e != nil || got != steps[0] {
				t.Fatalf("want %s got %s %v", steps[0], got, e)
			}
			fmt.Fprintln(client, "NAME", steps[1])
			steps = steps[2:]
		}
		got, e := readLine(reader)
		if e != nil || !strings.HasPrefix(got, want) {
			t.Fatal(got, e)
		}
		token, ok := strings.CutPrefix(got, "SESSION ")
		if ok {
			profileSession(token, reader)
		}
		return token
	}
	join := func(prefix, token string) {
		t.Helper()
		issued = ""
		client, server := net.Pipe()
		defer client.Close()
		client.SetDeadline(time.Now().Add(8 * time.Second))
		done := make(chan struct{})
		go func() {
			defer close(done)
			defer server.Close()
			h.handle(t.Context(), server)
		}()
		fmt.Fprintf(client, "%s resume@%s server %s\n", prefix, gameVersion, token)
		line, err := readLine(bufio.NewReader(client))
		<-done
		if err != nil || !strings.HasPrefix(line, "TICKET ") {
			t.Fatal(line, err)
		}
	}
	login("NAME_REQUIRED")
	if id, _, err := db.Lookup(t.Context(), subject); err != nil || id != "" {
		t.Fatal("cancel created a pilot", err)
	}
	token := login("SESSION ", "NAME_REQUIRED", "Bad Name", "NAME_INVALID", "Sky_One")
	if issued != "" {
		t.Fatal("login issued a room ticket")
	}
	join("DOM", token)
	first := issued
	if first != "1 Sky_One" {
		t.Fatal(first)
	}
	join("EDEN", login("SESSION "))
	if issued != first {
		t.Fatal(issued)
	}
	if err := h.users.Rename(t.Context(), "1", "Nova"); err != nil {
		t.Fatal(err)
	}
	subject = "456789012345678902"
	if os.Getenv("BITTITAN_TEST_NATIVE_HOST") != "" {
		// Each unredeemed ticket still pins the former display name.
		for _, which := range []matchmaking.Room{matchmaking.Domination, matchmaking.Featured} {
			if busy, e := rooms.Current(which).NameInUse(t.Context(), "sky_one"); e != nil || !busy {
				t.Fatalf("room %d lost pending ticket: %v", which, e)
			}
		}
		login("NAME_TAKEN", "NAME_REQUIRED", "sky_ONE")
	}
	login("SESSION ", "NAME_REQUIRED", "NOVA", "NAME_TAKEN", "Other")
	subject = "0"
	login("REJECTED")
	subject = discordTestUser
	db.Close()
	login("ACCOUNT_UNAVAILABLE")
}
