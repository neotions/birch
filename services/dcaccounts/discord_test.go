package main

import (
	"context"
	"crypto/sha256"
	"errors"
	"io"
	"net"
	"net/http"
	"net/http/httptest"
	"net/url"
	"reflect"
	"strings"
	"testing"
	"time"
)

const (
	discordTestApp      = "123456789012345678"
	discordTestUser     = "456789012345678901"
	discordTestCode     = "private_code+/?&="
	discordTestVerifier = "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"
	discordTestToken    = `{"access_token":"private_token","refresh_token":"private_refresh","token_type":"Bearer","scope":"identify"}`
)

type discordRoundTrip func(*http.Request) (*http.Response, error)

func (rt discordRoundTrip) RoundTrip(r *http.Request) (*http.Response, error) {
	return rt(r)
}

func discordReply(status int, body string) *http.Response {
	return &http.Response{
		StatusCode:    status,
		Header:        make(http.Header),
		Body:          io.NopCloser(strings.NewReader(body)),
		ContentLength: -1, // Also exercise the streaming limit without a Content-Length.
	}
}

func TestDiscordIdentifyPKCE(t *testing.T) {
	var calls int
	p := discordProvider{clientID: discordTestApp, transport: discordRoundTrip(func(r *http.Request) (*http.Response, error) {
		calls++
		if deadline, ok := r.Context().Deadline(); !ok || time.Until(deadline) > 10*time.Second {
			t.Fatal("provider request has no bounded deadline")
		}
		if r.Header.Get("Accept") != "application/json" || r.UserAgent() == "" {
			t.Fatal("missing Discord request headers")
		}
		switch calls {
		case 1:
			if r.Method != "POST" || r.URL.String() != "https://discord.com/api/oauth2/token" ||
				r.Header.Get("Content-Type") != "application/x-www-form-urlencoded" || r.Header.Get("Authorization") != "" {
				t.Fatal("wrong public client exchange")
			}
			defer r.Body.Close()
			want := url.Values{
				"client_id": {discordTestApp}, "grant_type": {"authorization_code"},
				"redirect_uri": {"http://127.0.0.1:51234/callback"},
				"code":         {discordTestCode}, "code_verifier": {discordTestVerifier},
			}
			if r.ParseForm() != nil || !reflect.DeepEqual(r.PostForm, want) {
				t.Fatal("exchange must send exactly the public client PKCE form")
			}
			return discordReply(200, discordTestToken), nil
		case 2:
			if r.Method != "GET" || r.URL.String() != "https://discord.com/api/v10/users/@me" ||
				r.Header.Get("Authorization") != "Bearer private_token" {
				t.Fatal("wrong identity request")
			}
			return discordReply(200, `{"id":"456789012345678901","username":"private_name","avatar":"private_avatar"}`), nil
		default:
			t.Fatal("unexpected additional provider request")
			return nil, nil
		}
	})}
	id, err := p.identify(context.Background(), discordTestCode, discordTestVerifier)
	if err != nil || calls != 2 || id != discordTestUser {
		t.Fatal("expected the exact Discord snowflake, without profile data")
	}
}

func TestDiscordRejectsInvalidProviderResults(t *testing.T) {
	for _, tc := range []struct {
		name     string
		identity bool
		status   int
		body     string
	}{
		{"transport failure", false, 0, ""},
		{"token redirect", false, 307, discordTestToken},
		{"identity redirect", true, 302, `{"id":"123"}`},
		{"token denied", false, 400, "private_code"},
		{"identity denied", true, 401, "private_name"},
		{"missing scope", false, 200, `{"access_token":"x","token_type":"Bearer"}`},
		{"extra scope", false, 200, strings.Replace(discordTestToken, "identify", "identify email", 1)},
		{"different token type", false, 200, strings.Replace(discordTestToken, "Bearer", "Basic", 1)},
		{"empty token", false, 200, strings.Replace(discordTestToken, "private_token", "", 1)},
		{"unsafe token", false, 200, strings.Replace(discordTestToken, "private_token", `private\r\nheader`, 1)},
		{"trailing data", false, 200, discordTestToken + "{}"},
		{"oversized token response", false, 200, discordTestToken + strings.Repeat(" ", discordBodyLimit)},
		{"oversized profile", true, 200, `{"id":"123"}` + strings.Repeat(" ", discordBodyLimit)},
		{"numeric JSON", true, 200, `{"id":456789012345678901}`},
		{"missing ID", true, 200, `{"username":"private_name"}`},
		{"zero", true, 200, `{"id":"0"}`},
		{"leading zero", true, 200, `{"id":"0123456789"}`},
		{"overflow", true, 200, `{"id":"18446744073709551616"}`},
		{"non-numeric", true, 200, `{"id":"private_name"}`},
	} {
		t.Run(tc.name, func(t *testing.T) {
			var calls int
			p := discordProvider{clientID: discordTestApp, transport: discordRoundTrip(func(r *http.Request) (*http.Response, error) {
				calls++
				if r.Body != nil {
					r.Body.Close()
				}
				if tc.identity && calls == 1 {
					return discordReply(200, discordTestToken), nil
				}
				if tc.status == 0 {
					return nil, errors.New("private_token")
				}
				resp := discordReply(tc.status, tc.body)
				resp.Header.Set("Location", "https://redirect.invalid/private_code")
				return resp, nil
			})}
			id, err := p.identify(context.Background(), discordTestCode, discordTestVerifier)
			want := 1
			if tc.identity {
				want = 2
			}
			if err != errDiscordAuth || id != "" || calls != want {
				t.Fatal("invalid exchange continued, followed a redirect, or disclosed provider details")
			}
		})
	}
}

func TestDiscordRejectsInvalidInputBeforeNetwork(t *testing.T) {
	p := discordProvider{clientID: discordTestApp, transport: discordRoundTrip(func(*http.Request) (*http.Response, error) {
		t.Fatal("invalid request reached provider")
		return nil, nil
	})}
	for _, pair := range [][2]string{
		{"", discordTestVerifier}, {"bad\ncode", discordTestVerifier}, {strings.Repeat("a", 513), discordTestVerifier},
		{"code", "too_short"}, {"code", strings.Repeat("a", 129)}, {"code", discordTestVerifier + "="},
	} {
		if id, err := p.identify(context.Background(), pair[0], pair[1]); err == nil || id != "" {
			t.Fatal("accepted an invalid code or verifier")
		}
	}
	p.clientID = "+123"
	if _, err := p.identify(context.Background(), discordTestCode, discordTestVerifier); err == nil {
		t.Fatal("accepted a signed ID")
	}
	if !validDiscordID("18446744073709551615") {
		t.Fatal("must support the unsigned 64-bit snowflake range")
	}
}

func TestDiscordCallbackOnlyConsumesOneMatchingRequest(t *testing.T) {
	c := &discordCallback{state: "private_state", done: make(chan string, 1)}
	const ok = "/callback?state=private_state&code=private_code"
	send := func(method, host, path string, want int) {
		t.Helper()
		req := httptest.NewRequest(method, path, nil)
		req.Host = host
		resp := httptest.NewRecorder()
		c.ServeHTTP(resp, req)
		if resp.Code != want || strings.Contains(resp.Body.String(), "private") ||
			resp.Header().Get("Cache-Control") != "no-store" || resp.Header().Get("Referrer-Policy") != "no-referrer" {
			t.Fatal("unexpected or unsafe callback response")
		}
	}
	send("POST", discordListen, ok, 400)
	send("GET", "different.local:51234", ok, 400)
	for _, path := range []string{
		"/other?state=private_state&code=private_code", "/callback?code=private_code",
		"/callback?state=wrong&code=private_code", "/callback?state=wrong&error=access_denied",
		"/callback?state=private_state&code=", "/callback?state=private_state&code=bad%0Acode",
		ok + "&state=private_state", ok + "&code=other", ok + "&error=access_denied", ok + "&invalid=%zz",
	} {
		send("GET", discordListen, path, 400)
	}
	if len(c.done) != 0 {
		t.Fatal("an unsolicited callback consumed the browser session")
	}
	send("GET", discordListen, ok, 200)
	if len(c.done) != 1 || <-c.done != "private_code" {
		t.Fatal("callback did not return the original code")
	}
	send("GET", discordListen, ok, 400)
}

// Exercise the real IPv4 listener. The fake browser only visits the local
// redirect, and the provider tests above never create a network connection.
func TestDiscordBrowserCode(t *testing.T) {
	digest := sha256.Sum256([]byte(discordTestVerifier))
	challenge := rawURL.EncodeToString(digest[:])
	var previousState string
	for _, denied := range []bool{false, true} {
		open := func(address string) error {
			u, err := url.Parse(address)
			if err != nil || u.Scheme != "https" || u.Host != "discord.com" || u.Path != "/oauth2/authorize" {
				t.Fatal("unexpected authorization endpoint")
			}
			q := u.Query()
			state := q.Get("state")
			nonce, err := rawURL.DecodeString(state)
			if err != nil || len(nonce) != 32 || state == previousState {
				t.Fatal("missing or reused OAuth state")
			}
			previousState = state
			if len(q) != 7 || q.Get("client_id") != discordTestApp || q.Get("response_type") != "code" ||
				q.Get("redirect_uri") != "http://127.0.0.1:51234/callback" || q.Get("scope") != "identify" ||
				q.Get("code_challenge_method") != "S256" || q.Get("code_challenge") != challenge {
				t.Fatal("browser received unexpected authorization parameters")
			}
			callback := url.Values{"state": {state}}
			if denied {
				callback.Set("error", "access_denied")
				callback.Set("error_description", "private_name")
			} else {
				callback.Set("code", discordTestCode)
			}
			client := &http.Client{Transport: &http.Transport{DisableKeepAlives: true}, Timeout: 2 * time.Second}
			resp, err := client.Get(discordRedirectURI + "?" + callback.Encode())
			if err != nil {
				t.Fatal("the listener must be bound before the browser opens")
			}
			defer resp.Body.Close()
			body, err := io.ReadAll(resp.Body)
			if err != nil || resp.StatusCode != 200 || strings.Contains(string(body), "private") {
				t.Fatal("callback failed or exposed credentials")
			}
			return nil
		}
		code, err := browserCode(context.Background(), discordTestApp, challenge, open)
		if denied {
			if err == nil || strings.Contains(err.Error(), "private") || code != "" {
				t.Fatal("expected a sanitized denial")
			}
		} else if err != nil || code != discordTestCode {
			t.Fatal("browser did not deliver the authorization code")
		}
	}
}

func TestDiscordBrowserCleanupAndCancellation(t *testing.T) {
	challenge := rawURL.EncodeToString(make([]byte, 32))
	noOpen := func(string) error { t.Fatal("unexpected browser launch"); return nil }
	if _, err := browserCode(context.Background(), discordTestApp, "not_a_digest", noOpen); err == nil {
		t.Fatal("malformed challenge accepted")
	}
	busy, err := net.Listen("tcp4", discordListen)
	if err != nil {
		t.Fatal("could not reserve loopback port for the test")
	}
	defer busy.Close()
	if _, err := browserCode(context.Background(), discordTestApp, challenge, noOpen); err == nil {
		t.Fatal("listener bound an alternate port")
	}
	busy.Close()
	if _, err := browserCode(context.Background(), discordTestApp, challenge, func(raw string) error {
		return errors.New(raw)
	}); err == nil || strings.Contains(err.Error(), "state=") {
		t.Fatal("browser error exposed the authorization URL")
	}
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	if _, err := browserCode(ctx, discordTestApp, challenge, func(string) error {
		cancel()
		return nil
	}); !errors.Is(err, context.Canceled) {
		t.Fatal("cancelled browser session did not return")
	}
	timeout, stop := context.WithTimeout(context.Background(), 100*time.Millisecond)
	defer stop()
	if _, err := browserCode(timeout, discordTestApp, challenge, func(string) error { return nil }); !errors.Is(err, context.DeadlineExceeded) {
		t.Fatal("browser session did not respect its deadline")
	}
}
