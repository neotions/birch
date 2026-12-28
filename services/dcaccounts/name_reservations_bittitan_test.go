//go:build bittitan

package main

import (
	"context"
	"errors"
	"fmt"
	"strings"
	"testing"
	"time"

	"birch.local/dcaccounts/internal/accounts"
	"birch.local/dcaccounts/internal/gateway"
	"birch.local/dcaccounts/internal/matchmaking"
)

func TestRenameAcrossRoomLifetimes(t *testing.T) {
	store, id := testCareer(t)
	ctx := t.Context()
	token, err := store.IssueSession(id)
	if err != nil {
		t.Fatal(err)
	}
	rooms := &matchmaking.Directory[*accountHost]{}
	users := accounts.New(store, rooms.NameInUse)
	active, pending, unknown := false, false, false
	rooms.Set(matchmaking.Domination, &accountHost{nameInUse: func(_ context.Context, key string) (bool, error) {
		return key == "flight_1" && active, nil
	}})
	rooms.Set(matchmaking.Featured, &accountHost{nameInUse: func(_ context.Context, key string) (bool, error) {
		if unknown {
			return false, context.DeadlineExceeded
		}
		return key == "flight_1" && pending, nil
	}})
	command := func(action string) string { return gateway.Profile(ctx, users, token, "ACCOUNT "+id+" "+action) }
	if err = users.Official("room", id+" 1 1 0 1"); err != nil {
		t.Fatal(err)
	}
	if got := command("SAVE 2 0 3829 Late Shift"); !strings.Contains(got, " 1 3829 Late Shift|") {
		t.Fatal(got)
	}
	if got := command("RENAME Bad Name"); got != "NAME_INVALID" {
		t.Fatal(got)
	}
	if got := command("RENAME FLIGHT_1"); !strings.Contains(got, " FLIGHT_1 100 ") {
		t.Fatal(got)
	}
	if _, _, err = users.Confirm(ctx, "27", "Fisher"); err != nil {
		t.Fatal(err)
	}
	if got := command("RENAME fIsHer"); got != "NAME_TAKEN" {
		t.Fatal(got)
	}
	if got := command("GET"); !strings.Contains(got, " FLIGHT_1 100 ") {
		t.Fatal("failed rename changed profile", got)
	}

	// Simulate a delayed native issue reply. Rename must be independent
	// of that response while reclamation is barred until the reply settles.
	started, release := make(chan struct{}), make(chan struct{})
	done := make(chan error, 1)
	go func() {
		_, issueErr := users.Issue(token, id, func(owner, name string) (string, error) {
			close(started)
			if owner != id || name != "FLIGHT_1" {
				return "", errProtocol
			}
			select {
			case <-ctx.Done():
				return "", ctx.Err()
			case <-release:
				return "a1", nil
			}
		})
		done <- issueErr
	}()
	<-started
	if got := command("RENAME Nova"); !strings.HasPrefix(got, "STATE "+id+" Nova 100 ") || !strings.Contains(got, " 1 3829 Late Shift|") {
		t.Fatal(got)
	}
	claim := func() error { _, _, err := users.Confirm(ctx, "28", "Flight_1"); return err }
	held := func(when string) {
		t.Helper()
		if e := claim(); !errors.Is(e, accounts.ErrNameTaken) {
			t.Fatalf("%s: %v", when, e)
		}
	}
	held("in flight")
	pending = true
	close(release)
	if err = <-done; err != nil {
		t.Fatal(err)
	}
	held("pending ticket")
	if _, err = users.Issue(token, id, func(owner, name string) (string, error) {
		if owner != id || name != "Nova" {
			return "", errProtocol
		}
		return "a2", nil
	}); err != nil {
		t.Fatal(err)
	}
	active = true
	held("multiple rooms")
	pending = false
	held("session in reconnect grace")
	active = false
	unknown = true
	if e := claim(); !errors.Is(e, context.DeadlineExceeded) {
		t.Fatal("uncertain room released a name", e)
	}
	rooms.Set(matchmaking.Featured, nil) // confirmed process exit
	if e := claim(); e != nil {
		t.Fatal("released name blocked by account session", e)
	}
	if got := command("GET"); !strings.Contains(got, " Nova 100 ") {
		t.Fatal(got)
	}
	if got := command("RENAME Echo"); !strings.Contains(got, " Echo 100 ") {
		t.Fatal(got)
	}
	if _, _, e := users.Confirm(ctx, "29", "Nova"); e != nil {
		t.Fatal("unused former name retained", e)
	}
}

func TestReclaimRejectsStaleRoomCheck(t *testing.T) {
	store, id := testCareer(t)
	ctx := t.Context()
	probed, answer := make(chan struct{}), make(chan struct{})
	users := accounts.New(store, func(ctx context.Context, _ string) (bool, error) {
		close(probed)
		select {
		case <-answer:
			return false, nil
		case <-ctx.Done():
			return false, ctx.Err()
		}
	})
	if err := users.Rename(ctx, id, "Nova"); err != nil {
		t.Fatal(err)
	}
	result := make(chan error, 1)
	go func() { _, _, e := users.Confirm(ctx, "77", "FLIGHT_1"); result <- e }()
	<-probed
	// The owner may reclaim their own name, then rename again. Although
	// both the spelling and owner are unchanged, the generation differs.
	for _, name := range []string{"Flight_1", "Echo"} {
		if err := users.Rename(ctx, id, name); err != nil {
			t.Fatal(err)
		}
	}
	close(answer)
	if err := <-result; !errors.Is(err, accounts.ErrNameTaken) {
		t.Fatal("stale name reservation accepted", err)
	}
}

func TestNameProbeDrainsLateReply(t *testing.T) {
	pipe := make(chan string, 2)
	c := newCampaign(requestWriter(pipe), newTestProfiles(t))
	ctx, cancel := context.WithCancel(t.Context())
	done := make(chan error, 1)
	go func() { _, e := c.nameInUse(ctx, "flight_1"); done <- e }()
	if got := <-pipe; got != "NAME_IN_USE flight_1\n" {
		t.Fatal(got)
	}
	cancel()
	if err := <-done; !errors.Is(err, context.Canceled) {
		t.Fatal(err)
	}
	if _, err := c.nameInUse(t.Context(), "echo"); err == nil {
		t.Fatal("did not fail closed")
	}
	c.replies <- "FREE"
	go func() { _, e := c.issue("1", "Pilot"); done <- e }()
	select {
	case got := <-pipe:
		if got != "ISSUE 1 Pilot\n" {
			t.Fatal(got)
		}
	case <-time.After(time.Second):
		t.Fatal("late reply wedged pipe")
	}
	c.replies <- "TICKET a1"
	if err := <-done; err != nil {
		t.Fatal(err)
	}
}

type requestWriter chan string

func (w requestWriter) Write(p []byte) (int, error) { w <- string(p); return len(p), nil }

func TestCareerKitsSaveAndRestore(t *testing.T) {
	store, id := testCareer(t)
	var revision int
	for kit := 0; kit <= 3839; kit++ {
		if !accounts.ValidKit(kit) {
			continue
		}
		summary, err := store.SaveClass(id, 0, accounts.Class{Name: "Scout", Revision: revision, Kit: kit})
		revision++
		if err != nil || summary.Slots[0].Kit != kit || summary.Slots[0].Revision != revision {
			t.Fatal(kit, err)
		}
		restored, err := store.ReadCareer(id)
		if err != nil || restored.Slots != summary.Slots {
			t.Fatal(fmt.Sprintf("roundtrip %d: %v", kit, err))
		}
	}
	if revision != 960 {
		t.Fatalf("round-tripped %d kits", revision)
	}
}
