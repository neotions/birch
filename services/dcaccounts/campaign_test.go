//go:build !bittitan

package main

import (
	"bufio"
	"context"
	"errors"
	"io"
	"math"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
	"time"
)

const campaignTestName = "Cave_Scout-2"

func TestCampaignInterleavedProgressAndTicket(t *testing.T) {
	store := newTestProfiles(t)
	c := newCampaign(io.Discard, store)
	events := "ONLINE 1\nSAVE " + discordTestUser + " 2 0 0 0 0\nTICKET 123abc\n" +
		"SAVE " + discordTestUser + " 2 83.375 0 0 0 0\nONLINE 2\n" +
		"SAVE 123 1 15.5 3 0 0 0 450\n"
	// End of input closes the private stream. Legacy saves must be committed
	// even while the single ticket reply waits for its caller.
	_ = c.readEvents(bufio.NewReader(strings.NewReader(events)))
	if reply, ok := <-c.replies; !ok || reply != "TICKET 123abc" {
		t.Fatal("progress or population events consumed a ticket reply")
	}
	if _, ok := <-c.replies; ok || c.online.Load() != 2 {
		t.Fatal("unexpected second reply or incorrect population")
	}
	expectProfile(t, store, discordTestUser, profile{Class: 2, XP: 83.375})

	var requests strings.Builder
	restarted := newCampaign(&requests, &profileStore{dir: store.dir, clientID: store.clientID})
	for _, tc := range []struct{ id, request string }{
		{discordTestUser, "RESTORE " + discordTestUser + " 2 83.375 0 0 0 0 "},
		{"123", "RESTORE4 123 1 15.5 3 0 0 0 450 "},
		{"0", "ISSUE 0 "},
		{"999999999999999999", "ISSUE 999999999999999999 "},
	} {
		requests.Reset()
		restarted.replies <- "TICKET 123abc"
		ticket, err := restarted.issue(tc.id, campaignTestName)
		if err != nil || ticket != "123abc" || requests.String() != tc.request+campaignTestName+"\n" {
			t.Fatal("the restarted host did not select the correct account admission request")
		}
	}
}

func TestCampaignRejectsInvalidProgress(t *testing.T) {
	for _, invalid := range []string{
		"SAVE 0 2 10", "SAVE 01 2 10", "SAVE 123 4 10", "SAVE 123 0 10",
		"SAVE 123 1 -1", "SAVE 123 1 NaN", "SAVE 123 1 +Inf", "SAVE 123 1 10000001",
		"SAVE 123 3 10 extra", "SAVE 123 2", "ONLINE 255", "ONLINE -1",
		"SAVE 123 1 100 0 0 0 0 " + strings.Repeat("0", maxCampaignLine),
		"SAVE 123 1 100 0 0 0 0 0 1 0 400 40 200 1 0 0 0 0 0",
		"SAVE 123 1 100 0 0 0 0 0 1 0 400 40 200 1 0 0 0 0 0 0 0",
		"SAVE 123 1 100 0 0 0 0 0 1 0 NaN 40 200 1 0 0 0 0 0 0",
		"SAVE 123 1 100 0 0 0 0 0 2 0 36 166 108 1 0 0 0 0 0 0",
		"SAVE 123 1 100 0 0 0 0 0 2 255 36 166 108 1 0 450 38 310 0 0",
		"SAVE 123 1 100 0 16 0 0 0",
		"SAVE6 123 1 100 0 16 0 0 0 0 0",
		"SAVE6 123 1 100 0 16 0 0 0 0 0 1",
		"SAVE6 123 1 100 0 16 0 0 0 0 0 0 0",
		"SAVE6 123 1 100 0 16 0 0 0 253402300800 0 0",
		"SAVE6 123 1 100 0 16 0 0 0 0 253402300800 0",
		"SAVE6 123 1 100 0 16 0 0 0 0 -1 0",
		"SAVE6 123 1 100 0 0 0 0 0 0 1800001260 0",
		"SAVE 123 1 100 0 32 0 0 0",
		"SAVE6 123 1 100 0 64 0 0 0 0 0 0",
		"SAVE6 123 1 100 0 80 0 0 0 0 0 0",
		"SAVE6 123 1 100 0 96 0 0 0 0 0 0",
		"SAVE6 123 1 100 0 128 0 0 0 0 0 0",
	} {
		store := newTestProfiles(t)
		c := newCampaign(io.Discard, store)
		// A valid suffix distinguishes immediate rejection from an ordinary EOF.
		stream := invalid + "\nSAVE 123 1 99 0 0 0\nTICKET 456\n"
		err := c.readEvents(bufio.NewReader(strings.NewReader(stream)))
		if !errors.Is(err, errProtocol) || len(c.replies) != 0 {
			t.Fatal("invalid event did not stop the private stream")
		}
		if _, err := os.Stat(store.dir); !errors.Is(err, os.ErrNotExist) {
			t.Fatal("malformed progress created a save")
		}
	}
}

func TestCampaignSavesAndRestoresBothPoses(t *testing.T) {
	store := newTestProfiles(t)
	const progress = " 3 91.625 43 11 1800000000 0 225 "
	const loc = "2 2 418.75 140.25 105.375 1.2345679 -1.58 612.33 79.2 520.103 -14.625 0.25"
	const save = "SAVE " + discordTestUser + progress
	c := newCampaign(io.Discard, store)
	events := save + "1 0 400 40 300 0.5 0 0 0 0 0 0\nONLINE 0\n" + save + loc + "\n"
	_ = c.readEvents(bufio.NewReader(strings.NewReader(events)))
	expectProfile(t, store, discordTestUser, profile{
		Class: 3, XP: 91.625, Coins: 43, Unlocks: 11, FeastUntil: 1800000000, Skills: 225,
		Location: location{Area: 2, Checkpoint: 2, X: 418.75, Y: 140.25, Z: 105.375, Yaw: 1.2345679, Pitch: -1.58,
			ReturnX: 612.33, ReturnY: 79.2, ReturnZ: 520.103, ReturnYaw: -14.625, ReturnPitch: 0.25},
	})
	var requests strings.Builder
	restarted := newCampaign(&requests, &profileStore{dir: store.dir, clientID: store.clientID})
	restarted.replies <- "TICKET 123abc"
	ticket, err := restarted.issue(discordTestUser, "Moon Brook")
	if err != nil || ticket != "123abc" || requests.String() != "RESTORE5 "+discordTestUser+progress+loc+" Moon Brook\n" {
		t.Fatal("incorrect private RESTORE5 fields")
	}
}

func TestCampaignTravelWithAndWithoutLocation(t *testing.T) {
	for _, place := range []string{"0", "2 2 418.75 140.25 105.375 1.2345679 -1.58 612.33 79.2 520.103 -14.625 0.25"} {
		store := newTestProfiles(t)
		const progress = discordTestUser + " 3 91.625 43 31 1800000000 0 225 1800001200 1800001260 "
		c := newCampaign(io.Discard, store)
		err := c.readEvents(bufio.NewReader(strings.NewReader("SAVE6 " + progress + place + "\n")))
		if !errors.Is(err, io.EOF) {
			t.Fatal(err)
		}
		var requests strings.Builder
		restarted := newCampaign(&requests, &profileStore{dir: store.dir, clientID: store.clientID})
		restarted.replies <- "TICKET 123abc"
		_, err = restarted.issue(discordTestUser, "Moon Brook")
		if err != nil || requests.String() != "RESTORE6 "+progress+place+" Moon Brook\n" {
			t.Fatalf("wrong travel restore %q, %v", requests.String(), err)
		}
	}
}

func TestCampaignNativeProfileRestart(t *testing.T) {
	game := os.Getenv("DC_TEST_GAME")
	if game == "" {
		t.Skip("Set DC_TEST_GAME to the installed dangerous_cavern.exe for the native restart test.")
	}
	if !filepath.IsAbs(game) || !strings.EqualFold(filepath.Base(game), "dangerous_cavern.exe") {
		t.Fatal("DC_TEST_GAME must be the absolute path of dangerous_cavern.exe")
	}
	dir := filepath.Join(t.TempDir(), "Server")
	runNativeAccountSession(t, game, dir, "fresh", "BOOTSTRAP_FRESH discipline=2 xp=0 verified=1 presentation=ok coins=0 unlocks=0 gear=1")
	store := &profileStore{dir: dir, clientID: defaultDiscordID}
	fresh, found, err := store.load(discordTestUser)
	if err != nil || !found || fresh.Location.Area != 1 || fresh != (profile{Class: 2, Location: fresh.Location}) {
		t.Fatalf("the new character did not save its Brook position: %+v, %v", fresh, err)
	}
	// The bootstrap chooses a class but does not engage in combat. Seed a
	// fractional award and a distinct position in the open Hearth aisle.
	progress := profile{Class: 2, XP: 83.375, Coins: 17, Unlocks: 15, FeastUntil: 1800000000, Layout: 0x9876543201, Location: fresh.Location}
	progress.Location.X += 0.25
	progress.Location.Yaw += 0.125
	if err := store.save(discordTestUser, progress); err != nil {
		t.Fatal(err)
	}
	output := runNativeAccountSession(t, game, dir, "returning", "BOOTSTRAP_RETURNING discipline=2 xp=83.375 verified=1 presentation=ok coins=17 unlocks=15 gear=4")
	expectReturnedVisit(t, output, "brook", progress.Location)
	expectProfile(t, store, discordTestUser, progress)
}

func expectReturnedVisit(t *testing.T, output, area string, place location) {
	t.Helper()
	if !strings.Contains(output, "\nBOOTSTRAP_AREA "+area+"\n") {
		t.Fatalf("the title did not mount the expected %s visit", area)
	}
	_, pose, ok := strings.Cut(output, "\nBOOTSTRAP_LOCATION ")
	line, _, _ := strings.Cut(pose, "\n")
	values := strings.Fields(line)
	if !ok || len(values) != 5 {
		t.Fatal("no restored pose in the client baseline")
	}
	fields := place.poseFields()
	for i, text := range values {
		value, err := strconv.ParseFloat(text, 32)
		if err != nil || !(math.Abs(value-float64(*fields[i])) < 0.01) {
			t.Fatalf("restored pose field %d differs from the saved value", i)
		}
	}
}

// The network client can accept a cave visit even if the title lobby rejects
// it. Drive the actual game executable through both lobby and presentation.
func TestCampaignNativeReturnToKnockwater(t *testing.T) {
	game := os.Getenv("DC_TEST_GAME")
	if game == "" {
		t.Skip("Set DC_TEST_GAME to exercise the installed Windows title lobby.")
	}
	dir := filepath.Join(t.TempDir(), "Server")
	store := &profileStore{dir: dir, clientID: defaultDiscordID}
	progress := profile{Class: 2, XP: 83.375, Coins: 17, Location: location{
		Area: 2, Checkpoint: 1, X: 184, Y: 152, Z: 128, Yaw: .75, Pitch: -.125,
		ReturnX: 435, ReturnY: 40, ReturnZ: 310,
	}}
	if err := store.save(discordTestUser, progress); err != nil {
		t.Fatal(err)
	}
	output := runNativeAccountSession(t, game, dir, "returning",
		"BOOTSTRAP_RETURNING discipline=2 xp=83.375 verified=1 presentation=ok coins=17 unlocks=0 gear=1")
	expectReturnedVisit(t, output, "knockwater", progress.Location)
	expectCaveProfile(t, store, progress)

	// After a host restart the Tarn is behind closed crossings. Keep the
	// character in the cave at the nearest reachable checkpoint (route[6]).
	late := progress
	late.Location.Checkpoint = 5
	late.Location.X, late.Location.Y, late.Location.Z = 267, 56, 263
	if err := store.save(discordTestUser, late); err != nil {
		t.Fatal(err)
	}
	output = runNativeAccountSession(t, game, dir, "returning",
		"BOOTSTRAP_RETURNING discipline=2 xp=83.375 verified=1 presentation=ok coins=17 unlocks=0 gear=1")
	progress.Location.Yaw, progress.Location.Pitch = 1.6, 0
	expectReturnedVisit(t, output, "knockwater", progress.Location)
	expectCaveProfile(t, store, progress)
}

func expectCaveProfile(t *testing.T, store *profileStore, progress profile) {
	t.Helper()
	// The motor settles the feet slightly above the packed floor.
	settled, found, err := store.load(discordTestUser)
	if err != nil || !found || !(math.Abs(float64(settled.Location.Y-progress.Location.Y)) < .001) {
		t.Fatal("the restored checkpoint did not settle on the cave floor")
	}
	progress.Location.Y = settled.Location.Y
	expectProfile(t, store, discordTestUser, progress)
}

func TestPackagedNativeAccountDrainAndRestart(t *testing.T) {
	native := os.Getenv("DC_TEST_NATIVE_HOST")
	probe := os.Getenv("DC_TEST_NATIVE_CLIENT")
	if native == "" || probe == "" {
		t.Skip("Set DC_TEST_NATIVE_HOST and DC_TEST_NATIVE_CLIENT to run the package fixture.")
	}
	if !filepath.IsAbs(native) || !filepath.IsAbs(probe) {
		t.Fatal("Use absolute executable paths for the package fixture.")
	}
	store := newTestProfiles(t)
	progress := profile{Class: 2, XP: 83.375, Coins: 17, Unlocks: strangeMatter | touchedRail | turnedRail,
		ReturnUntil: 1800001200, MatterUntil: 1800001260}
	if err := store.save(discordTestUser, progress); err != nil {
		t.Fatal(err)
	}
	for _, restored := range []bool{false, true} {
		t.Run(strconv.FormatBool(restored), func(t *testing.T) {
			ctx, cancel := context.WithTimeout(t.Context(), 45*time.Second)
			defer cancel()
			host := exec.CommandContext(ctx, native, "--account-pipe")
			host.Dir = t.TempDir()
			in, err := host.StdinPipe()
			if err != nil {
				t.Fatal(err)
			}
			defer in.Close()
			out, err := host.StdoutPipe()
			if err != nil || host.Start() != nil {
				t.Fatal("Could not launch the packaged native process.")
			}
			hostWaited := false
			defer func() {
				if !hostWaited {
					cancel()
					_ = host.Wait()
				}
			}()
			reader := bufio.NewReaderSize(out, maxLine)
			line, err := readLine(reader)
			port, found := strings.CutPrefix(line, "READY ")
			if !found || err != nil {
				t.Fatal("The native process did not load both packaged worlds.")
			}
			c := newCampaign(in, store)
			read := make(chan error, 1)
			go func() { read <- c.readEvents(reader) }()
			ticket, err := c.issue(discordTestUser, "Fixture")
			if err != nil {
				t.Fatal("Could not issue an isolated account ticket.")
			}
			client := exec.CommandContext(ctx, probe,
				"--gtest_filter=CavernCampaignClient.PackagedAccountPipeSavesConnectedPlayerAndRestoresOnRestart")
			client.Dir = host.Dir
			client.Env = append(os.Environ(), "CAVERN_FIXTURE_INVITE=birch-invite://v1/127.0.0.1:"+port+"/"+ticket)
			marker := "CAVERN_FIXTURE_MOVED"
			if restored {
				client.Env = append(client.Env, "CAVERN_FIXTURE_RESUME=1")
				marker = "CAVERN_FIXTURE_RESTORED"
			}
			clientOutput, err := client.StdoutPipe()
			if err != nil || client.Start() != nil {
				t.Fatal("Could not launch the private network probe.")
			}
			clientWaited := false
			defer func() {
				if !clientWaited {
					cancel()
					_ = client.Wait()
				}
			}()
			scanner := bufio.NewScanner(clientOutput)
			reached := false
			for scanner.Scan() {
				if scanner.Text() == marker {
					reached = true
					break
				}
			}
			if !reached {
				t.Fatal("The probe did not reach the expected connected state.")
			}
			if err := c.stop(); err != nil {
				t.Fatal(err)
			}
			if err := <-read; !errors.Is(err, io.EOF) || !c.stopped.Load() {
				t.Fatal("The native process failed to acknowledge a completed shutdown.")
			}
			waitErr := host.Wait()
			hostWaited = true
			if waitErr != nil {
				t.Fatal(waitErr)
			}
			_, _ = io.Copy(io.Discard, clientOutput)
			waitErr = client.Wait()
			clientWaited = true
			if waitErr != nil {
				t.Fatal("The private network probe failed.")
			}
			saved, found, err := store.load(discordTestUser)
			if err != nil || !found || saved.Location.Area != 1 || saved.Location.Yaw != -.625 ||
				saved.Location.Pitch != .25 || saved.Class != progress.Class ||
				saved.XP != progress.XP || saved.Coins != progress.Coins || saved.Unlocks != progress.Unlocks ||
				saved.ReturnUntil != progress.ReturnUntil || saved.MatterUntil != progress.MatterUntil {
				t.Fatal("The connected player's progress was not saved and restored.")
			}
		})
	}
}

func runNativeAccountSession(t *testing.T, game, dir, role, want string) string {
	t.Helper()
	ctx, cancel := context.WithTimeout(t.Context(), 90*time.Second)
	defer cancel()
	host := exec.CommandContext(ctx, filepath.Join(filepath.Dir(game), "dangerous_cavern_host.exe"), "--account-pipe")
	host.Dir = t.TempDir()
	host.Env = append(os.Environ(), "SDL_VIDEO_DRIVER=disabled-for-headless-bootstrap")
	in, err := host.StdinPipe()
	if err != nil {
		t.Fatal("could not create the private command pipe")
	}
	defer in.Close()
	out, err := host.StdoutPipe()
	if err != nil {
		t.Fatal("could not create the private event pipe")
	}
	defer out.Close()
	if err := host.Start(); err != nil {
		t.Fatal("could not start the installed account host")
	}
	var finished chan error
	var c *campaign
	defer func() {
		// A bare EOF can race the client's disconnect and lose the final
		// position. Exercise the same progress flush as an orderly restart.
		stop := time.AfterFunc(5*time.Second, cancel)
		defer stop.Stop()
		if finished != nil {
			if err := c.stop(); err != nil {
				t.Error("could not request final progress")
				_ = in.Close()
			}
			if err := <-finished; !errors.Is(err, io.EOF) || !c.stopped.Load() {
				t.Error("native progress did not drain cleanly")
			}
		}
		_ = in.Close()
		if err := host.Wait(); err != nil {
			t.Errorf("%s account host did not shut down cleanly", role)
		}
	}()
	stream := bufio.NewReaderSize(out, maxLine)
	ready, err := readLine(stream)
	port, ok := strings.CutPrefix(ready, "READY ")
	n, parseErr := strconv.ParseUint(port, 10, 16)
	if err != nil || !ok || parseErr != nil || n == 0 {
		t.Fatalf("%s account host did not publish a loopback port", role)
	}
	c = newCampaign(in, &profileStore{dir: dir, clientID: defaultDiscordID})
	finished = make(chan error, 1)
	go func() { finished <- c.readEvents(stream) }()
	ticket, err := c.issue(discordTestUser, campaignTestName)
	if err != nil {
		t.Fatalf("%s account admission failed", role)
	}
	localProfile := t.TempDir()
	invite := "birch-invite://v1/127.0.0.1:" + port + "/" + ticket
	client := exec.CommandContext(ctx, game, "--verify-coop-bootstrap", role, localProfile, invite)
	client.Dir = host.Dir
	client.Env = host.Env
	// Never print command lines, invites, or raw subprocess diagnostics.
	output, err := client.Output()
	if err != nil {
		t.Fatalf("%s game bootstrap failed", role)
	}
	lines := "\n" + strings.ReplaceAll(string(output), "\r\n", "\n") + "\n"
	if !strings.Contains(lines, "\n"+want+"\n") || strings.Contains(lines, "birch-invite://") {
		t.Fatalf("%s game did not report the expected verified character and presentation", role)
	}
	if entries, err := os.ReadDir(localProfile); err != nil || len(entries) != 0 {
		t.Fatal("online play touched the local solo profile")
	}
	return lines
}
