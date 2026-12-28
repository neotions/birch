package main

import (
	"bufio"
	"bytes"
	"context"
	"crypto/ed25519"
	"crypto/sha256"
	"crypto/tls"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/netip"
	"net/url"
	"strings"
	"sync/atomic"
	"testing"
	"time"
)

func TestRelayConnectionNumberDoesNotConsumeOrInterpretGamePayload(t *testing.T) {
	prefix := []byte{6, 0xb1, 1, 0, 18, 0, 8, 0}
	const correlation = uint64(25419813)
	marked := binary.LittleEndian.AppendUint64(prefix, correlation)
	legacy := []byte{6, 0xb1, 1, 0, 11, 0, 16, 0}
	legacy = binary.LittleEndian.AppendUint64(legacy, 42)
	legacy = binary.LittleEndian.AppendUint64(legacy, 6789)
	for _, tc := range []struct {
		frame []byte
		want  uint64
	}{
		{append(append([]byte(nil), marked...), legacy...), correlation},
		{legacy, 0},
		{marked[:11], 0},
	} {
		reader := bufio.NewReader(bytes.NewReader(tc.frame))
		if got := connectionNumber(reader); got != tc.want {
			t.Fatalf("connection number: got %d, want %d", got, tc.want)
		}
		forwarded, err := io.ReadAll(reader)
		if err != nil || !bytes.Equal(forwarded, tc.frame) {
			t.Fatal("checking the marker changed the game stream")
		}
	}
}

// Use the production TLS handshake, client callback, admission protocol and
// game tunnel. Only Discord and the native ticket issuer are test doubles.
func startParty(t *testing.T, h *accountHost) party {
	t.Helper()
	listener, err := net.Listen("tcp4", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	cfg, pin, err := sessionTLS()
	if h.config.serverKey != nil {
		cfg, pin, err = serverTLS(h.config.serverKey)
	}
	if err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithCancel(t.Context())
	h.party = party{address: listener.Addr().(*net.TCPAddr).AddrPort(), pin: pin, key: randomString(16)}
	if h.config.serverKey != nil {
		h.party.key = "server"
	}
	finished := make(chan error, 1)
	go func() {
		finished <- serve(ctx, tls.NewListener(listener, cfg), nil, 12, func(conn net.Conn) { h.handle(ctx, conn) })
	}()
	t.Cleanup(func() {
		cancel()
		select {
		case err := <-finished:
			if err != nil {
				t.Error(err)
			}
		case <-time.After(4 * time.Second):
			t.Error("party did not shut down")
		}
	})
	if h.config.serverKey != nil {
		return h.party
	}
	p, err := parseParty(h.party.invite(h.party.address.Addr()))
	if err != nil || p != h.party {
		t.Fatal("invite failed to round trip")
	}
	return p
}

func TestAccountHostVerifiesDiscordBeforeIssuing(t *testing.T) {
	var authorized, issued atomic.Bool
	expectedChallenge := make(chan string, 1)
	verify := discordProvider{clientID: defaultDiscordID, transport: discordRoundTrip(func(r *http.Request) (*http.Response, error) {
		switch r.URL.String() {
		case discordTokenURL:
			if err := r.ParseForm(); err != nil {
				return nil, err
			}
			sum := sha256.Sum256([]byte(r.PostForm.Get("code_verifier")))
			if rawURL.EncodeToString(sum[:]) != <-expectedChallenge || r.PostForm.Get("code") != discordTestCode || r.PostForm.Get("client_secret") != "" {
				return nil, errors.New("invalid PKCE request")
			}
			return discordReply(200, discordTestToken), nil
		case discordUserURL:
			if r.Header.Get("Authorization") != "Bearer private_token" {
				return nil, errors.New("missing token")
			}
			authorized.Store(true)
			return discordReply(200, "{\"id\":\""+discordTestUser+"\"}"), nil
		}
		return nil, errors.New("unexpected destination")
	})}
	_, key, err := ed25519.GenerateKey(nil)
	if err != nil {
		t.Fatal(err)
	}
	h := &accountHost{online: func() int32 { return 2 }, config: hostConfig{serverKey: key, discord: verify, discordOnly: true}, issue: func(id, name string) (string, error) {
		if !authorized.Load() || id != discordTestUser || name != "Brook Keeper" || issued.Swap(true) {
			return "", errors.New("unverified issuer call")
		}
		return "8123ff", nil
	}}
	p := startParty(t, h)
	cfg := serverConfig{Address: p.address.String(), ClientID: defaultDiscordID, Fingerprint: rawURL.EncodeToString(p.pin[:])}
	if status := queryStatus(t.Context(), cfg, t.TempDir()); status != "ONLINE "+cfg.Address+" 2 5" {
		t.Fatalf("bad server status: %s", status)
	}
	if h.access.acquire("server") != nil {
		t.Fatal("public status grants play")
	}
	if _, err := p.requestTicket(t.Context(), "guest", "Brook Keeper", nil); err == nil || issued.Load() {
		t.Fatal("guest admitted")
	}
	ticket, err := p.requestTicket(t.Context(), "discord", "Brook Keeper", func(raw string) error {
		u, err := url.Parse(raw)
		if err != nil {
			return err
		}
		q := u.Query()
		if q.Get("client_id") != defaultDiscordID || u.Host != "discord.com" || q.Get("redirect_uri") != discordRedirectURI || q.Get("scope") != "identify" {
			return errors.New("unexpected authorization URL")
		}
		expectedChallenge <- q.Get("code_challenge")
		response, err := http.Get(discordRedirectURI + "?state=" + url.QueryEscape(q.Get("state")) + "&code=" + url.QueryEscape(discordTestCode))
		if err != nil {
			return err
		}
		response.Body.Close()
		if response.StatusCode != 200 {
			return errors.New("callback rejected")
		}
		return nil
	})
	if err != nil || !issued.Load() || ticket != "8123ff" {
		t.Fatalf("Discord did not produce one verified ticket: %v", err)
	}
	for i := 0; i < 2; i++ {
		release := h.access.acquire(p.key)
		if release == nil {
			t.Fatal("verified join or reconnect lost access")
		}
		release()
	}
	h.access.mu.Lock()
	h.access.grants[p.key].expires = time.Now().Add(-time.Minute)
	h.access.mu.Unlock()
	if h.access.acquire(p.key) != nil {
		t.Fatal("expired grant accepted")
	}
}

func TestFullServerDoesNotOpenBrowser(t *testing.T) {
	p := startParty(t, &accountHost{online: func() int32 { return playerLimit }})
	_, err := p.requestTicket(t.Context(), "discord", "Player", func(string) error {
		t.Fatal("opened browser for a full server")
		return nil
	})
	if err == nil || !strings.Contains(err.Error(), "server is full") {
		t.Fatal("server did not explain player capacity")
	}
}

func TestInvitePrivacyAndDisabledDiscord(t *testing.T) {
	var calls atomic.Int32
	p := startParty(t, &accountHost{issue: func(id, name string) (string, error) {
		calls.Add(1)
		if id != "0" || name != "Guest" {
			t.Error("wrong guest")
		}
		return "a1", nil
	}})
	ctx := t.Context()
	if _, err := p.requestTicket(ctx, "discord", "Guest", nil); err == nil || !strings.Contains(err.Error(), "no Discord") {
		t.Fatal("disabled Discord")
	}
	wrong := p
	wrong.pin[0] ^= 1
	if _, err := wrong.requestTicket(ctx, "guest", "Guest", nil); err == nil {
		t.Fatal("accepted a different host")
	}
	wrong = p
	wrong.key = randomString(16)
	if _, err := wrong.requestTicket(ctx, "guest", "Guest", nil); err == nil {
		t.Fatal("accepted wrong invite secret")
	}
	if calls.Load() != 0 {
		t.Fatal("issued ticket before validating invite")
	}
	if ticket, err := p.requestTicket(ctx, "guest", "Guest", nil); err != nil || ticket != "a1" {
		t.Fatalf("guest failed: %v", err)
	}
	for _, name := range []string{"0 X\nISSUE 1 Y", "", "  ", "--_", "excessively long name", " bad", "two  spaces", "end "} {
		if validName(name) {
			t.Error("accepted invalid name")
		}
	}
	valid := p.invite(p.address.Addr())
	for _, uri := range []string{valid + "\n", valid + "/x", valid[:len(valid)-1], strings.Replace(valid, "127.0.0.1", "localhost", 1), strings.Repeat("a", 300)} {
		if _, err := parseParty(uri); err == nil {
			t.Fatal("malformed URI accepted")
		}
	}
}

func TestJoinHelperKeepsTunnelForResumeAndStopsWithGame(t *testing.T) {
	if !persistentCharacters {
		// Bit Titans keeps public admission and has no direct LAN join.
		p := party{address: netip.MustParseAddrPort("127.0.0.1:38120"), key: randomString(16)}
		for _, destination := range []string{p.invite(p.address.Addr()), "server"} {
			line := "discord@" + gameVersion + " " + destination + " Pilot\n"
			if err := runJoin(t.Context(), strings.NewReader(line), io.Discard); !errors.Is(err, errInvite) {
				t.Fatal("retired route reached the network", err)
			}
		}
		return
	}
	listener, err := net.Listen("tcp4", loopback+":0")
	if err != nil {
		t.Fatal(err)
	}
	defer listener.Close()
	go func() {
		for {
			c, err := listener.Accept()
			if err != nil {
				return
			}
			go func() { defer c.Close(); io.Copy(c, c) }()
		}
	}()
	p := startParty(t, &accountHost{gameAddr: listener.Addr().String(), issue: func(string, string) (string, error) { return "f35", nil }})
	input, game := io.Pipe()
	defer game.Close()
	result, output := io.Pipe()
	defer result.Close()
	done := make(chan error, 1)
	go func() { done <- runJoin(t.Context(), input, output); output.Close() }()
	fmt.Fprintln(game, "guest", p.invite(p.address.Addr()), "A-2")
	ready, err := readLine(bufio.NewReader(result))
	if err != nil || !strings.HasPrefix(ready, "READY birch-invite://v1/127.0.0.1:") || !strings.HasSuffix(ready, "/f35") {
		t.Fatalf("invalid local ticket: %v", err)
	}
	address := strings.TrimSuffix(strings.TrimPrefix(ready, "READY birch-invite://v1/"), "/f35")
	for range 2 {
		c, err := net.DialTimeout("tcp4", address, time.Second)
		if err != nil {
			t.Fatal(err)
		}
		c.SetDeadline(time.Now().Add(3 * time.Second))
		payload := "first\x00frame\n" + strings.Repeat("123456789", 2000)
		if _, err := io.WriteString(c, payload); err != nil {
			t.Fatal(err)
		}
		data := make([]byte, len(payload))
		if _, err := io.ReadFull(c, data); err != nil || string(data) != payload {
			t.Fatal("tunnel changed a frame")
		}
		c.Close()
	}
	game.Close()
	select {
	case err := <-done:
		if err != nil {
			t.Error(err)
		}
	case <-time.After(3 * time.Second):
		t.Fatal("orphaned join helper")
	}
}

func TestInviteHints(t *testing.T) {
	p := party{address: netip.MustParseAddrPort("127.0.0.1:38120"), key: randomString(16)}
	base := p.invite(p.address.Addr())
	for _, tc := range []struct {
		id       string
		required bool
		hint     string
	}{{"", false, "/guest"}, {discordTestApp, true, "/discord"}, {discordTestApp, false, ""}} {
		cfg := hostConfig{discord: discordProvider{clientID: tc.id}, discordOnly: tc.required}
		got, err := parseParty(base + cfg.loginHint())
		if err != nil || got != p || cfg.loginHint() != tc.hint {
			t.Error("incorrect host login hint")
		}
	}
	for _, invalid := range []string{"/guest/discord", "/other", "/"} {
		if _, err := parseParty(base + invalid); err == nil {
			t.Error("accepted malformed login hint")
		}
	}
}

func TestHostOptionsAndAllowList(t *testing.T) {
	t.Setenv("BIRCH_DISCORD_CLIENT_ID", "")
	for _, args := range [][]string{{"--bind", "0.0.0.0"}, {"--port", "65536"}, {"--advertise", "203.0.113.1"}, {"--discord-only", "--client-id="}, {"--client-id", "not-an-id"}, {"--allow", "localhost"}} {
		if _, err := parseHost(args); err == nil {
			t.Errorf("accepted %v", args)
		}
	}
	c, err := parseHost([]string{"--allow", "127.0.0.2"})
	if err != nil || !c.bind.IsLoopback() || !c.allows(netip.MustParseAddr("127.0.0.2")) ||
		!c.allows(c.bind) || c.allows(netip.MustParseAddr("127.0.0.3")) {
		t.Fatal("source filter")
	}
}
