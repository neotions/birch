//go:build bittitan

package main

import (
	"bufio"
	"fmt"
	"net"
	"net/http"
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
	room := &accountHost{identities: s, config: hostConfig{serverKey: []byte{1}, discordOnly: true, discord: provider},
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
	h := &accountHost{domination: room}
	exchange := func(line string) string {
		t.Helper()
		client, server := net.Pipe()
		defer client.Close()
		client.SetDeadline(time.Now().Add(5 * time.Second))
		done := make(chan struct{})
		go func() { defer close(done); defer server.Close(); h.handle(t.Context(), server) }()
		fmt.Fprintln(client, "DOM", line)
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
	token, ok := strings.CutPrefix(exchange("login@"+gameVersion+" server Flight_1"), "SESSION ")
	if !ok || len(token) != 43 {
		t.Fatal("missing profile session")
	}
	state := exchange("PROFILE " + token + " GET")
	if !strings.HasPrefix(state, "STATE "+id+" Flight_1 ") || strings.Contains(state, discordTestUser) ||
		strings.Contains(state, hash) || strings.Contains(state, "discord_name") {
		t.Fatal("wrong profile")
	}
	if exchange("resume@"+gameVersion+" server "+token) != "FULL" {
		t.Fatal("full room admitted player")
	}
	full = false
	if !strings.HasPrefix(exchange("resume@"+gameVersion+" server "+token), "TICKET ") {
		t.Fatal("resume failed")
	}
}

func testCareer(t *testing.T) (*identityStore, string) {
	t.Helper()
	s := testRegistry(t, t.TempDir()).(*identityStore)
	id, _, err := s.resolve(t.Context(), discordTestUser, "Flight_1")
	if err != nil {
		t.Fatal(err)
	}
	return s, id
}
func TestCareerMilestones(t *testing.T) {
	s, id := testCareer(t)
	for i := 1; i <= 10; i++ {
		for range 2 {
			if err := s.official("host", fmt.Sprintf("%s 1 %d 0 1", id, i)); err != nil {
				t.Fatal(err)
			}
		}
	}
	c, err := s.change(id, time.Now(), nil)
	if err != nil || c.XP != 3400*4 || c.Guns[0] != 1000*4 || c.Counts[0] != 10 || c.Ranked != c.XP {
		t.Fatal(c, err)
	}
	for _, kind := range []int{1, 2, 1, 2} {
		if err = c.award(5, kind, false); err != nil {
			t.Fatal(err)
		}
	}
	if c.Counts[5] != 2 || c.Guns[5] != 700*4 || c.XP != (3400+700+2400)*4 {
		t.Fatal(c)
	}
	if c.award(15, 1, true) == nil || c.award(0, -1, true) == nil {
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
	id, _, err := s.resolve(t.Context(), discordTestUser, "Pilot_1")
	if err != nil {
		t.Fatal(err)
	}
	if err = s.official("host", id+" 1 1 0 1"); err != nil {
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
	if err != nil || c.Used != dailyLimit || c.XP != dailyLimit || c.Guns[0] != dailyLimit || c.Counts[0] != 0 || c.Ranked != 0 {
		t.Fatal(c, err)
	}
	c, err = s.reward(id, "0", 0, 1, "round", now.Add(time.Second))
	if err != nil || c.Used != 0 || c.XP != dailyLimit {
		t.Fatal(c, err)
	}
	c, err = s.reward(id, "new", 5, 2, "round", now.Add(time.Second))
	if err != nil || c.Used != 250 || c.Guns[5] != 250 {
		t.Fatal(c, err)
	}
	c.Used = dailyLimit - 40
	if c.award(1, 1, true) != nil || c.Guns[1] != 40 || c.Used != dailyLimit {
		t.Fatal(c)
	}
}
func TestCareerSessionAndClasses(t *testing.T) {
	s, id := testCareer(t)
	token, err := s.issueSession(id)
	if err != nil {
		t.Fatal(err)
	}
	if s.profile("bad", "GET") != "SIGNEDOUT" {
		t.Fatal("unverified session")
	}
	if got := s.profile(token, "SAVE 2 0 15 Scout"); !strings.Contains(got, " 1 15 Scout|") {
		t.Fatal(got)
	}
	if got := s.profile(token, "SAVE 2 0 25 Conflict"); !strings.Contains(got, " 1 15 Scout|") {
		t.Fatal(got)
	}
	if s.profile(token, "SAVE 2 1 4000 Invalid") != "ERROR" {
		t.Fatal("invalid kit")
	}
	if got := s.profile(token, "SAVE 2 1 3829 Sticky"); !strings.Contains(got, " 2 3829 Sticky|") {
		t.Fatal(got)
	}
	if got := s.profile(token, "GET"); !strings.Contains(got, " 2 3829 Sticky|") {
		t.Fatal("lost Dexter sticky class", got)
	}
	if s.profile(token, "LOGOUT") != "SIGNEDOUT" || s.profile(token, "GET") != "SIGNEDOUT" {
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
	for kit := -1; kit <= 3840; kit++ {
		if validKit(kit) != valid[kit] {
			t.Fatalf("kit %d accepted=%v", kit, validKit(kit))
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
	token, err := s.issueSession(id)
	if err != nil {
		t.Fatal(err)
	}
	if got := s.profile(token, "SAVE 2 0 2405 Jammer"); !strings.Contains(got, " 1 2405 Jammer|") {
		t.Fatal(got)
	}
	if got := s.profile(token, "SAVE 2 0 5 Stale"); !strings.Contains(got, " 1 2405 Jammer|") {
		t.Fatal("stale device overwrote hero")
	}
}
