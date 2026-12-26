//go:build bittitan

package main

import (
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

func testRegistry(t *testing.T, dir string) identityRegistry {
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
			_, _, err := s.resolve(t.Context(), fmt.Sprint(i+1), name)
			results <- err
		}()
	}
	close(start)
	a, b := <-results, <-results
	if a != nil {
		a, b = b, a
	}
	if a != nil || !errors.Is(b, errTakenUsername) {
		t.Fatalf("expected a single winner: %v %v", a, b)
	}
}

func TestIdentityRestartAndRestore(t *testing.T) {
	dir := t.TempDir()
	s := testRegistry(t, dir)
	for _, bad := range []string{"", "AB", "Sky Pilot", "----", "a/b", "éab", "12345678901234567"} {
		if _, _, err := s.resolve(t.Context(), discordTestUser, bad); !errors.Is(err, errInvalidUsername) {
			t.Fatalf("%q: %v", bad, err)
		}
	}
	if _, _, err := s.resolve(t.Context(), "0", "Sky"); err == nil {
		t.Fatal("accepted guest")
	}
	id, name, err := s.resolve(t.Context(), discordTestUser, "Sky-9")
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
		got, display, err := db.resolve(t.Context(), discordTestUser, "Different")
		if err != nil || got != id || display != name {
			t.Fatal(got, display, err)
		}
		if _, _, err := db.resolve(t.Context(), "77", "sky-9"); !errors.Is(err, errTakenUsername) {
			t.Fatal(err)
		}
		other, _, err := db.resolve(t.Context(), "77", "Sky_123456789012")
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
			var closeRoom func()
			var err error
			ctx, cancel := context.WithCancel(t.Context())
			t.Cleanup(cancel)
			host, closeRoom, err = startCompetitive(ctx, exe, cfg, p, cancel, mode)
			if err != nil {
				t.Fatal(err)
			}
			t.Cleanup(closeRoom)
		}
		host.identities = db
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
	h := &accountHost{domination: room("--domination"), eden: room("--eden-playlist")}
	join := func(prefix, name, want string) {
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
		fmt.Fprintf(client, "%s discord@%s server %s\n", prefix, gameVersion, name)
		reader := bufio.NewReader(client)
		if line, err := readLine(reader); err != nil || !strings.HasPrefix(line, "AUTH ") {
			t.Fatal(line, err)
		}
		fmt.Fprintln(client, "CODE", discordTestCode)
		line, err := readLine(reader)
		<-done
		if err != nil || !strings.HasPrefix(line, want) {
			t.Fatal(line, err)
		}
		if want != "TICKET " && issued != "" {
			t.Fatal("issued a ticket after rejection")
		}
	}
	join("DOM", "Bad Name", "NAME_INVALID")
	join("DOM", "Sky_One", "TICKET ")
	first := issued
	if first != "1 Sky_One" {
		t.Fatal(first)
	}
	join("EDEN", "Renamed", "TICKET ")
	if issued != first {
		t.Fatal(issued)
	}
	subject = "456789012345678902"
	join("EDEN", "sky_ONE", "NAME_TAKEN")
	subject = "0"
	join("DOM", "Unknown", "REJECTED")
	subject = discordTestUser
	db.Close()
	join("DOM", "Another", "ACCOUNT_UNAVAILABLE")
}
