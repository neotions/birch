package main

import (
	"bytes"
	"crypto/sha256"
	"encoding/binary"
	"errors"
	"math"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
)

const (
	profileApp  = "123456789012345678"
	profileUser = "456789012345678901"
)

func newTestProfiles(t *testing.T) *profileStore {
	t.Helper()
	return &profileStore{dir: filepath.Join(t.TempDir(), "profiles"), clientID: profileApp}
}

func expectProfile(t *testing.T, store *profileStore, subject string, want profile) {
	t.Helper()
	// Reopen without any in-memory state, as a new host would.
	fresh := &profileStore{dir: store.dir, clientID: store.clientID}
	got, found, err := fresh.load(subject)
	if err != nil || !found || got != want {
		t.Fatalf("reopened profile = %+v, found = %v, err = %v, want %+v", got, found, err, want)
	}
}

func TestProfilesPersistByAccountAndApplication(t *testing.T) {
	s := newTestProfiles(t)
	if _, found, err := s.load(profileUser); err != nil || found {
		t.Fatal("missing save should be a new character")
	}
	if _, err := os.Stat(s.dir); !errors.Is(err, os.ErrNotExist) {
		t.Fatal("a read created a profile directory")
	}
	const otherID = "555555555555555555"
	other := &profileStore{dir: s.dir, clientID: otherID}
	for _, tc := range []struct {
		store   *profileStore
		subject string
		p       profile
	}{
		{s, profileUser, profile{Class: 2, XP: 83.375}},
		{s, otherID, profile{Class: 3, XP: 0}},
		{other, profileUser, profile{Class: 1, XP: 10_000_000}},
	} {
		if _, found, err := tc.store.load(tc.subject); err != nil || found {
			t.Fatal("a different user or Discord application shared this save")
		}
		if err := tc.store.save(tc.subject, tc.p); err != nil {
			t.Fatal(err)
		}
	}
	expectProfile(t, s, profileUser, profile{Class: 2, XP: 83.375})
	expectProfile(t, s, otherID, profile{Class: 3})
	expectProfile(t, other, profileUser, profile{Class: 1, XP: 10_000_000})
	files, err := os.ReadDir(s.dir)
	if err != nil || len(files) != 3 {
		t.Fatal("expected one initial generation per app and account")
	}
	for _, file := range files {
		data, err := os.ReadFile(filepath.Join(s.dir, file.Name()))
		if err != nil || len(data) != profileSize {
			t.Fatal("invalid profile file")
		}
		for _, id := range []string{profileApp, profileUser, otherID} {
			if strings.Contains(file.Name(), id) || bytes.Contains(data, []byte(id)) {
				t.Fatal("raw account or application ID leaked into the save")
			}
		}
	}
}

func TestProfilesRejectGuestAndInvalidInputBeforeWriting(t *testing.T) {
	s := newTestProfiles(t)
	for _, subject := range []string{"", "0", "01", "name", "../path", "18446744073709551616"} {
		if _, found, err := s.load(subject); found || !errors.Is(err, errProfileInvalid) {
			t.Fatal("invalid account accepted on read")
		}
		if err := s.save(subject, profile{Class: 1}); !errors.Is(err, errProfileInvalid) {
			t.Fatal("invalid account accepted on write")
		}
	}
	for _, bad := range []profile{
		{Class: 0}, {Class: 4}, {Class: 255}, {Class: 2, XP: -0.25}, {Class: 2, XP: 10_000_001},
		{Class: 1, XP: float32(math.NaN())}, {Class: 1, XP: float32(math.Inf(1))}, {Class: 1, XP: float32(math.Inf(-1))},
	} {
		if err := s.save(profileUser, bad); !errors.Is(err, errProfileInvalid) {
			t.Fatal("invalid class or XP accepted")
		}
	}
	s.clientID = ""
	if err := s.save(profileUser, profile{Class: 1}); !errors.Is(err, errProfileInvalid) {
		t.Fatal("guest-only host must not write account profiles")
	}
	if _, err := os.Stat(s.dir); !errors.Is(err, os.ErrNotExist) {
		t.Fatal("rejected input created files")
	}
}

func TestProfilesMonotonicXPAndBoundedRotation(t *testing.T) {
	s := newTestProfiles(t)
	for n := 1; n <= 10; n++ {
		p := profile{Class: 1, XP: float32(n) * 1.25}
		if err := s.save(profileUser, p); err != nil {
			t.Fatal(err)
		}
		expectProfile(t, s, profileUser, p)
	}
	changed := profile{Class: 3, XP: 12.5}
	if err := s.save(profileUser, changed); err != nil {
		t.Fatal(err)
	}
	if err := s.save(profileUser, profile{Class: 2, XP: 12.25}); !errors.Is(err, errProfileRegression) {
		t.Fatal("late progress report rolled back newer XP")
	}
	expectProfile(t, s, profileUser, changed)
	files, err := os.ReadDir(s.dir)
	if err != nil || len(files) != 2 {
		t.Fatal("save generations grew without bound or left a staging file")
	}
}

func TestProfilesFailClosedOnCommittedCorruption(t *testing.T) {
	for _, corruption := range []string{"truncated", "trailing", "version", "class", "nan", "wrong user", "changed XP", "damaged previous"} {
		t.Run(corruption, func(t *testing.T) {
			s := newTestProfiles(t)
			for _, xp := range []float32{1, 2} {
				if err := s.save(profileUser, profile{Class: 2, XP: xp}); err != nil {
					t.Fatal(err)
				}
			}
			key, _ := s.key(profileUser)
			file := s.slot(key, 2)
			data, err := os.ReadFile(file)
			if err != nil {
				t.Fatal(err)
			}
			switch corruption {
			case "truncated":
				data = data[:len(data)-1]
			case "trailing":
				data = append(data, 0)
			case "version":
				data[3]++
			case "class", "nan", "wrong user":
				r := profileRecord{profile: profile{Class: 2, XP: 2}, sequence: 2}
				if corruption == "class" {
					r.Class = 4
				} else if corruption == "nan" {
					r.XP = float32(math.NaN())
				} else {
					key, _ = s.key("999999999999999999")
				}
				encoded := r.encode(key)
				data = encoded[:]
			case "changed XP":
				data[13] ^= 1
			case "damaged previous":
				file = s.slot(key, 1)
				data = nil
			}
			if err := os.WriteFile(file, data, 0600); err != nil {
				t.Fatal(err)
			}
			if _, found, err := s.load(profileUser); found || !errors.Is(err, errProfileCorrupt) {
				t.Fatal("invalid committed save was accepted or silently ignored")
			}
			if err := s.save(profileUser, profile{Class: 3, XP: 100}); !errors.Is(err, errProfileCorrupt) {
				t.Fatal("new progress overwrote a damaged save")
			}
			if after, err := os.ReadFile(file); err != nil || !bytes.Equal(after, data) {
				t.Fatal("damaged bytes were not preserved")
			}
		})
	}
}

func TestProfilesRecoverInterruptedCommitAndFailedWrite(t *testing.T) {
	s := newTestProfiles(t)
	key, _ := s.key(profileUser)
	for _, xp := range []float32{1, 2} {
		if err := s.save(profileUser, profile{Class: 3, XP: xp}); err != nil {
			t.Fatal(err)
		}
	}
	// Simulate a stop after the inactive generation was cleared, before
	// the pending bytes were published. Only generation two is committed.
	if err := os.Remove(s.slot(key, 1)); err != nil {
		t.Fatal(err)
	}
	pending := s.path(key, ".pending")
	if err := os.WriteFile(pending, []byte("partial"), 0600); err != nil {
		t.Fatal(err)
	}
	expectProfile(t, s, profileUser, profile{Class: 3, XP: 2})
	next := profile{Class: 3, XP: 3}
	if err := s.save(profileUser, next); err != nil {
		t.Fatal(err)
	}
	expectProfile(t, s, profileUser, next)
	if err := os.Mkdir(pending, 0700); err != nil {
		t.Fatal(err)
	}
	if err := s.save(profileUser, profile{Class: 1, XP: 4}); !errors.Is(err, errProfileIO) {
		t.Fatal("blocked staging path did not report an error")
	}
	expectProfile(t, s, profileUser, next)
}

func TestProfilesSerializeOverlappingSaves(t *testing.T) {
	s := newTestProfiles(t)
	var group sync.WaitGroup
	for n := 1; n <= 12; n++ {
		group.Add(1)
		go func() {
			defer group.Done()
			err := s.save(profileUser, profile{Class: 2, XP: float32(n)})
			if err != nil && !errors.Is(err, errProfileRegression) {
				t.Errorf("concurrent save failed: %v", err)
			}
		}()
	}
	group.Wait()
	expectProfile(t, s, profileUser, profile{Class: 2, XP: 12})
}

func TestV1UpgradeAndPurchasesWithoutXP(t *testing.T) {
	store := newTestProfiles(t)
	key, err := store.key(profileUser)
	if err != nil {
		t.Fatal(err)
	}
	if err = os.MkdirAll(store.dir, 0700); err != nil {
		t.Fatal(err)
	}
	v1 := make([]byte, 17)
	copy(v1, "DCP\x01")
	binary.LittleEndian.PutUint64(v1[4:12], 1)
	v1[12] = 2
	binary.LittleEndian.PutUint32(v1[13:], math.Float32bits(83.375))
	hash := sha256.Sum256(append(key[:], v1...))
	if err = os.WriteFile(store.slot(key, 1), append(v1, hash[:]...), 0600); err != nil {
		t.Fatal(err)
	}
	p := profile{Class: 2, XP: 83.375}
	expectProfile(t, store, profileUser, p)
	p.Coins, p.Unlocks, p.FeastUntil = 11, 13, 1800000000
	if err = store.save(profileUser, p); err != nil {
		t.Fatal(err)
	}
	expectProfile(t, store, profileUser, p)
	p.Coins -= 3
	if err = store.save(profileUser, p); err != nil {
		t.Fatal(err)
	}
	expectProfile(t, store, profileUser, p)
	p.Unlocks = 0
	if !errors.Is(store.save(profileUser, p), errProfileRegression) {
		t.Fatal("accepted loss of permanent gear")
	}
}

func TestV2RewardsSurviveHotbarOnlySave(t *testing.T) {
	store := newTestProfiles(t)
	key, err := store.key(profileUser)
	if err != nil {
		t.Fatal(err)
	}
	if err = os.MkdirAll(store.dir, 0700); err != nil {
		t.Fatal(err)
	}
	p := profile{Class: 2, XP: 123.625, Coins: 12, Unlocks: 7, FeastUntil: 1800000000}
	data := profileRecord{profile: p, sequence: 1}.encode(key)
	copy(data[:4], "DCP\x02")
	hash := sha256.Sum256(append(key[:], data[:30]...))
	if err = os.WriteFile(store.slot(key, 1), append(data[:30], hash[:]...), 0600); err != nil {
		t.Fatal(err)
	}
	expectProfile(t, store, profileUser, p)
	p.Layout = 0x9876543201
	if err = store.save(profileUser, p); err != nil {
		t.Fatal(err)
	}
	expectProfile(t, store, profileUser, p)
	p.Layout = 0x9876543211
	if !errors.Is(store.save(profileUser, p), errProfileInvalid) {
		t.Fatal("duplicate slot accepted")
	}
}

func TestV3CharacterLearnsFishingWithoutCombatXP(t *testing.T) {
	store := newTestProfiles(t)
	key, err := store.key(profileUser)
	if err != nil {
		t.Fatal(err)
	}
	if err = os.MkdirAll(store.dir, 0700); err != nil {
		t.Fatal(err)
	}
	old := profile{Class: 2, XP: 127.375, Coins: 17, Unlocks: 13, FeastUntil: 1800000000, Layout: 0x9876543201}
	data := profileRecord{profile: old, sequence: 1}.encode(key)
	copy(data[:4], "DCP\x03")
	hash := sha256.Sum256(append(key[:], data[:38]...))
	if err = os.WriteFile(store.slot(key, 1), append(data[:38], hash[:]...), 0600); err != nil {
		t.Fatal(err)
	}
	expectProfile(t, store, profileUser, old)
	now := old
	now.Skills = 225 | 10<<12 | 150<<24 | 45<<36 | 1<<60
	if err = store.save(profileUser, now); err != nil {
		t.Fatal(err)
	}
	expectProfile(t, store, profileUser, now)
	if !errors.Is(store.save(profileUser, old), errProfileRegression) {
		t.Fatal("lost skills on stale save")
	}
	now.Skills |= 4095
	if !errors.Is(store.save(profileUser, now), errProfileInvalid) {
		t.Fatal("bad XP accepted")
	}
}

func TestV4ProfileMovesWithoutGainingXP(t *testing.T) {
	store := newTestProfiles(t)
	key, err := store.key(profileUser)
	if err != nil {
		t.Fatal(err)
	}
	if err := os.MkdirAll(store.dir, 0700); err != nil {
		t.Fatal(err)
	}
	p := profile{Class: 2, XP: 83.375, Coins: 11, Unlocks: 15, FeastUntil: 1800000000,
		Layout: 0x9876543201, Skills: 2200 | 450<<12 | 32<<36 | 3<<60}
	old := profileRecord{profile: p, sequence: 1}.encode(key)
	copy(old[:4], "DCP\x04")
	hash := sha256.Sum256(append(key[:], old[:46]...))
	if err := os.WriteFile(store.slot(key, 1), append(old[:46], hash[:]...), 0600); err != nil {
		t.Fatal(err)
	}
	expectProfile(t, store, profileUser, p)
	for i, loc := range []location{
		{Area: 1, X: 437.875, Y: 37.333332, Z: 292.125, Yaw: -24.456, Pitch: 0.919},
		{Area: 1, X: 437.875, Y: 37.333332, Z: 292.125, Yaw: -24.452, Pitch: 0.919},
		{Area: 2, Checkpoint: 2, X: 418, Y: 140, Z: 105, Yaw: 1.6, Pitch: -0.75,
			ReturnX: 612.33, ReturnY: 79.2, ReturnZ: 520.103, ReturnYaw: -6.123, ReturnPitch: 0.13},
		{Area: 1, X: 612.33, Y: 79.2, Z: 520.103, Yaw: -6.123, Pitch: 0.13},
	} {
		p.Location = loc
		for attempt := 0; attempt < 2; attempt++ {
			if err := store.save(profileUser, p); err != nil {
				t.Fatal(err)
			}
			expectProfile(t, store, profileUser, p)
			if r, err := store.current(key); err != nil || r.sequence != uint64(i+2) {
				t.Fatalf("wrong generation after move or duplicate save: %d, %v", r.sequence, err)
			}
		}
	}
}

func TestV5TravelUnlockAndDeadlinesPersistWithoutXPGain(t *testing.T) {
	store := newTestProfiles(t)
	key, err := store.key(profileUser)
	if err != nil {
		t.Fatal(err)
	}
	if err := os.MkdirAll(store.dir, 0700); err != nil {
		t.Fatal(err)
	}
	p := profile{Class: 2, XP: 83.375, Coins: 11, Unlocks: 4, FeastUntil: 1800000000,
		Layout: 0x9876543201, Skills: 225 | 1<<60,
		Location: location{Area: 2, Checkpoint: 2, X: 418, Y: 140, Z: 105, Yaw: 1.6, Pitch: -0.75,
			ReturnX: 612.33, ReturnY: 79.2, ReturnZ: 520.103, ReturnYaw: -6.123, ReturnPitch: 0.13}}
	old := profileRecord{profile: p, sequence: 1}.encode(key)
	copy(old[:4], "DCP\x05")
	hash := sha256.Sum256(append(key[:], old[:88]...))
	if err := os.WriteFile(store.slot(key, 1), append(old[:88], hash[:]...), 0600); err != nil {
		t.Fatal(err)
	}
	// An Ice Wand could have come from a cache. It does not prove a Hart victory.
	expectProfile(t, store, profileUser, p)
	for _, update := range []func(*profile){
		func(p *profile) { p.ReturnUntil = 1800001200 },
		func(p *profile) { p.Unlocks |= touchedRail },
		func(p *profile) { p.Unlocks |= strangeMatter },
		func(p *profile) { p.Unlocks |= turnedRail },
		func(p *profile) { p.MatterUntil = 1800001260 },
		func(p *profile) { p.Coins -= 4 },
	} {
		previous := p
		update(&p)
		if err := store.save(profileUser, p); err != nil {
			t.Fatal(err)
		}
		restarted := &profileStore{dir: store.dir, clientID: store.clientID}
		expectProfile(t, restarted, profileUser, p)
		if p.Coins == previous.Coins && !errors.Is(restarted.save(profileUser, previous), errProfileRegression) {
			t.Fatal("accepted a stale travel save")
		}
	}
}

func TestLocationValidationDuringSaveAndRead(t *testing.T) {
	store := newTestProfiles(t)
	if err := os.MkdirAll(store.dir, 0700); err != nil {
		t.Fatal(err)
	}
	key, _ := store.key(profileUser)
	for _, bad := range []location{
		{Area: 3}, {X: 1}, {Area: 1, Checkpoint: 1}, {Area: 1, ReturnPitch: 1},
		{Area: 1, X: 960}, {Area: 1, Y: 192}, {Area: 1, Z: -0.25}, {Area: 1, X: float32(math.NaN())},
		{Area: 1, Pitch: 1.581}, {Area: 1, Yaw: float32(math.Inf(-1))},
		{Area: 2, X: 512, ReturnX: 123}, {Area: 2, Z: 384, ReturnX: 123},
		{Area: 2, Checkpoint: 6, ReturnX: 123}, {Area: 2, X: 36, Y: 166, Z: 108},
		{Area: 2, ReturnX: 960}, {Area: 2, ReturnY: 192}, {Area: 2, ReturnZ: -1},
		{Area: 2, ReturnX: 123, ReturnYaw: float32(math.Inf(1))}, {Area: 2, ReturnX: 123, ReturnPitch: -1.581},
	} {
		p := profile{Class: 2, Location: bad}
		if !errors.Is(store.save(profileUser, p), errProfileInvalid) {
			t.Fatalf("wrote invalid location %+v", bad)
		}
		// Give the record a valid checksum so failure tests semantic validation.
		raw := profileRecord{profile: p, sequence: 1}.encode(key)
		if err := os.WriteFile(store.slot(key, 1), raw[:], 0600); err != nil {
			t.Fatal(err)
		}
		if _, ok, err := store.load(profileUser); ok || !errors.Is(err, errProfileCorrupt) {
			t.Fatalf("loaded invalid location %+v", bad)
		}
	}
}
