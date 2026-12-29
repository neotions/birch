//go:build bittitan

package main

import (
	"birch.local/dcaccounts/internal/accounts"
	"birch.local/dcaccounts/internal/gateway"
	"birch.local/dcaccounts/internal/matchmaking"
	"bufio"
	"fmt"
	"net"
	"net/http"
	"slices"
	"strings"
	"sync"
	"testing"
	"time"
)

func TestProfileWithoutRoomAdmission(t *testing.T) {
	s, id := testCareer(t)
	const hash = "a_0123456789abcdef0123456789abcdef"
	provider := discordProvider{clientID: discordTestApp, transport: discordRoundTrip(func(r *http.Request) (*http.Response, error) {
		if r.Method == "POST" {
			return discordReply(200, discordTestToken), nil
		}
		return discordReply(200, fmt.Sprintf(`{"id":"%s","username":"discord_name","avatar":"%s"}`, discordTestUser, hash)), nil
	})}
	full := true
	room := &accountHost{config: hostConfig{serverKey: []byte{1}, discordOnly: true, discord: provider},
		party: party{key: "server"}, online: func() int32 {
			if full {
				return dominationLimit
			}
			return 0
		},
		issue: func(subject, name string) (string, error) {
			if subject != id || name != "Flight_1" {
				return "", errProtocol
			}
			return "abc", nil
		}}
	rooms := &matchmaking.Directory[*accountHost]{}
	h := &accountHost{config: room.config, party: room.party, rooms: rooms, users: accounts.New(s, rooms.NameInUse)}
	exchange := func(line string) string {
		t.Helper()
		client, server := net.Pipe()
		defer client.Close()
		client.SetDeadline(time.Now().Add(5 * time.Second))
		done := make(chan struct{})
		go func() { defer close(done); defer server.Close(); h.handle(t.Context(), server) }()
		fmt.Fprintln(client, line)
		reader := bufio.NewReader(client)
		resp, err := readLine(reader)
		if strings.HasPrefix(resp, "AUTH ") {
			fmt.Fprintln(client, "CODE", discordTestCode)
			resp, err = readLine(reader)
		}
		if token, login := strings.CutPrefix(resp, "SESSION "); login {
			if profileSession(token, reader) != token+" avatars/"+discordTestUser+"/"+hash+".png" {
				t.Fatal("missing the verified avatar on the private login connection")
			}
		}
		<-done
		if err != nil {
			t.Fatal(err)
		}
		return resp
	}
	credentials, ok := strings.CutPrefix(exchange("USER login@"+gameVersion+" server"), "SESSION ")
	token, expected, _ := strings.Cut(credentials, " ")
	if !ok || len(token) != 43 || id != expected {
		t.Fatal("missing profile session")
	}
	state := exchange("USER PROFILE " + token + " GET")
	if !strings.HasPrefix(state, "STATE "+id+" Flight_1 ") || strings.Contains(state, discordTestUser) ||
		strings.Contains(state, hash) || strings.Contains(state, "discord_name") {
		t.Fatal("wrong profile")
	}
	if exchange("DOM resume@"+gameVersion+" server "+credentials) != "UNAVAILABLE" {
		t.Fatal("admitted without room")
	}
	rooms.Set(matchmaking.Domination, room)
	if exchange("DOM resume@"+gameVersion+" server "+credentials) != "FULL" {
		t.Fatal("full room admitted player")
	}
	full = false
	if exchange("DOM resume@"+gameVersion+" server "+token+" 99") != "CHANGED" {
		t.Fatal("admitted a different account")
	}
	if !strings.HasPrefix(exchange("DOM resume@"+gameVersion+" server "+credentials), "TICKET ") {
		t.Fatal("resume failed")
	}
}

func testCareer(t *testing.T) (*identityStore, string) {
	t.Helper()
	s := testRegistry(t, t.TempDir()).(*identityStore)
	id, _, err := accounts.New(s, nil).Confirm(t.Context(), discordTestUser, "Flight_1")
	if err != nil {
		t.Fatal(err)
	}
	return s, id
}
func TestCareerMilestones(t *testing.T) {
	s, id := testCareer(t)
	for i := 1; i <= 10; i++ {
		for range 2 {
			if err := accounts.New(s, nil).Official("host", fmt.Sprintf("%s 1 %d 0 1", id, i)); err != nil {
				t.Fatal(err)
			}
		}
	}
	c, err := s.change(id, time.Now(), nil)
	if err != nil || c.XP != 3400*4 || c.Guns[0] != 1000*4 || c.Counts[0] != 10 || c.Ranked != c.XP {
		t.Fatal(c, err)
	}
	for _, kind := range []int{1, 2, 1, 2} {
		if err = c.Award(5, kind, false); err != nil {
			t.Fatal(err)
		}
	}
	if c.Counts[5] != 2 || c.Guns[5] != 700*4 || c.XP != (3400+700+2400)*4 {
		t.Fatal(c)
	}
	if c.Award(15, 1, true) != nil || c.Award(16, 1, true) == nil || c.Award(0, -1, true) == nil {
		t.Fatal("invalid reward")
	}
}

func TestCareerRestart(t *testing.T) {
	dir := t.TempDir()
	registry, err := openIdentities(dir)
	if err != nil {
		t.Fatal(err)
	}
	s := registry.(*identityStore)
	id, _, err := accounts.New(s, nil).Confirm(t.Context(), discordTestUser, "Pilot_1")
	if err != nil {
		t.Fatal(err)
	}
	if err = accounts.New(s, nil).Official("host", id+" 1 1 0 1"); err != nil {
		t.Fatal(err)
	}
	if _, err = s.db.Exec("INSERT INTO pending_official VALUES(?, 'host/1/1',0,1),(?, 'host/1/2',1,1)", id, id); err != nil {
		t.Fatal(err)
	}
	if err = s.Close(); err != nil {
		t.Fatal(err)
	}
	s = testRegistry(t, dir).(*identityStore)
	c, err := s.change(id, time.Now(), nil)
	if err != nil || c.XP != 800 || c.Guns[0] != 400 || c.Guns[1] != 400 {
		t.Fatal(c, err)
	}
}
func TestCareerCapAcrossDevices(t *testing.T) {
	s, id := testCareer(t)
	now := time.Date(2030, 5, 5, 23, 59, 59, 0, time.UTC)
	if _, err := s.db.Exec("INSERT INTO ai_rounds VALUES('round',?,?)", id, now.Unix()+600); err != nil {
		t.Fatal(err)
	}
	var wg sync.WaitGroup
	for j := 0; j < 2; j++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for i := 0; i < 130; i++ {
				if _, err := s.reward(id, fmt.Sprint(i), 0, 1, "round", now); err != nil {
					t.Error(err)
					return
				}
			}
		}()
	}
	wg.Wait()
	c, err := s.change(id, now, nil)
	if err != nil || c.Used != accounts.DailyLimit || c.XP != accounts.DailyLimit || c.Guns[0] != accounts.DailyLimit || c.Counts[0] != 0 || c.Ranked != 0 {
		t.Fatal(c, err)
	}
	c, err = s.reward(id, "0", 0, 1, "round", now.Add(time.Second))
	if err != nil || c.Used != 0 || c.XP != accounts.DailyLimit {
		t.Fatal(c, err)
	}
	c, err = s.reward(id, "new", 5, 2, "round", now.Add(time.Second))
	if err != nil || c.Used != 250 || c.Guns[5] != 250 {
		t.Fatal(c, err)
	}
	c.Used = accounts.DailyLimit - 40
	if c.Award(1, 1, true) != nil || c.Guns[1] != 40 || c.Used != accounts.DailyLimit {
		t.Fatal(c)
	}
}
func TestCareerSessionAndClasses(t *testing.T) {
	s, id := testCareer(t)
	token, err := s.IssueSession(id)
	if err != nil {
		t.Fatal(err)
	}
	if gateway.Profile(t.Context(), accounts.New(s, nil), "bad", "GET") != "SIGNEDOUT" {
		t.Fatal("unverified session")
	}
	if got := gateway.Profile(t.Context(), accounts.New(s, nil), token, "SAVE 2 0 15 Scout"); !strings.Contains(got, " 1 15 Scout|") {
		t.Fatal(got)
	}
	if got := gateway.Profile(t.Context(), accounts.New(s, nil), token, "SAVE 2 0 25 Conflict"); !strings.Contains(got, " 1 15 Scout|") {
		t.Fatal(got)
	}
	if gateway.Profile(t.Context(), accounts.New(s, nil), token, "SAVE 2 1 4000 Invalid") != "ERROR" {
		t.Fatal("invalid kit")
	}
	if got := gateway.Profile(t.Context(), accounts.New(s, nil), token, "SAVE 2 1 3829 Sticky"); !strings.Contains(got, " 2 3829 Sticky|") {
		t.Fatal(got)
	}
	if got := gateway.Profile(t.Context(), accounts.New(s, nil), token, "GET"); !strings.Contains(got, " 2 3829 Sticky|") {
		t.Fatal("lost Dexter sticky class", got)
	}
	if gateway.Profile(t.Context(), accounts.New(s, nil), token, "LOGOUT") != "SIGNEDOUT" || gateway.Profile(t.Context(), accounts.New(s, nil), token, "GET") != "SIGNEDOUT" {
		t.Fatal("revocation")
	}
}

func TestHeroKits(t *testing.T) {
	valid := map[int]bool{}
	for hero := 0; hero < 6; hero++ {
		for _, primary := range []int{0, 1, 2, 3, 4, 7, 10, 12, 13, 14} {
			for _, anti := range []int{5, 6, 8, 9} {
				for ordnance := 0; ordnance < 3; ordnance++ {
					valid[hero*480+ordnance*160+primary*10+anti] = true
				}
				valid[2880+hero*160+primary*10+anti] = true
			}
		}
	}
	for kit := 0; kit < 3840; kit++ {
		valid[kit+3840] = valid[kit]
	}
	for kit := -1; kit <= 7680; kit++ {
		if accounts.ValidKit(kit) != valid[kit] {
			t.Fatalf("kit %d accepted=%v", kit, accounts.ValidKit(kit))
		}
	}
}

func TestHeroServerIsolation(t *testing.T) {
	first, second := party{}, party{}
	second.pin[0] = 1
	action := "ACCOUNT " + first.localOwner("42") + " SAVE 2 1 2405 Jammer"
	if got, ok := first.profileRequest(action); !ok || got != "ACCOUNT 42 SAVE 2 1 2405 Jammer" {
		t.Fatal("same installation lost its preset")
	}
	if _, ok := second.profileRequest(action); ok {
		t.Fatal("reused account ID inherited a former installation's classes")
	}
	s, id := testCareer(t)
	token, err := s.IssueSession(id)
	if err != nil {
		t.Fatal(err)
	}
	if got := gateway.Profile(t.Context(), accounts.New(s, nil), token, "SAVE 2 0 2405 Jammer"); !strings.Contains(got, " 1 2405 Jammer|") {
		t.Fatal(got)
	}
	if got := gateway.Profile(t.Context(), accounts.New(s, nil), token, "SAVE 2 0 5 Stale"); !strings.Contains(got, " 1 2405 Jammer|") {
		t.Fatal("stale device overwrote hero")
	}
}

// Synthetic contention, not a capacity claim. Use the same single writer
// and account operations as the two live native room readers.
func TestConcurrentCareerOperations(t *testing.T) {
	s, id := testCareer(t)
	users := accounts.New(s, nil)
	const batches = 20
	var work sync.WaitGroup
	start := make(chan struct{})
	durations := make(chan time.Duration, batches*5)
	before := s.db.Stats()
	began := time.Now()
	run := func(operation func(int) error) {
		work.Add(1)
		go func() {
			defer work.Done()
			<-start
			for i := range batches {
				at := time.Now()
				if err := operation(i); err != nil {
					t.Error(err)
				}
				durations <- time.Since(at)
			}
		}()
	}
	run(func(i int) error {
		_, err := users.IssueSession(id)
		return err
	})
	run(func(i int) error { return users.Rename(t.Context(), id, fmt.Sprintf("Pilot_%d", i)) })
	run(func(i int) error {
		saved, e := users.SaveClass(id, 1, accounts.Class{Name: "Scout", Revision: i, Kit: 3829})
		if e == nil && saved.Slots[1].Revision != i+1 {
			return errProtocol
		}
		return e
	})
	for _, room := range []string{"dom", "eden"} {
		run(func(i int) error { return users.Official(room, fmt.Sprintf("%s 1 %d 0 0", id, i+1)) })
	}
	close(start)
	work.Wait()
	elapsed := time.Since(began)
	close(durations)
	after := s.db.Stats()
	var times []time.Duration
	for d := range durations {
		times = append(times, d)
	}
	slices.Sort(times)
	var outstanding int
	if err := s.db.QueryRow("SELECT COUNT(*) FROM pending_official").Scan(&outstanding); err != nil || outstanding != 0 {
		t.Fatal("pending rewards", err, outstanding)
	}
	c, err := users.ReadCareer(id)
	if err != nil || c.Slots[1].Revision != batches || c.XP != 2*batches*200*4 {
		t.Fatal("lost change", err)
	}
	t.Logf("synthetic writes=%d clients=5 elapsed=%v ops/s=%.1f p95=%v p99=%v connection waits=%d total wait=%v remaining awards=%d",
		len(times), elapsed, float64(len(times))/elapsed.Seconds(), times[94], times[98], after.WaitCount-before.WaitCount, after.WaitDuration-before.WaitDuration, outstanding)
}
