package main

import (
	"context"
	"crypto/subtle"
	"encoding/json"
	"errors"
	"io"
	"log"
	"net"
	"net/http"
	"net/url"
	"regexp"
	"strconv"
	"strings"
	"sync/atomic"
	"time"
)

const (
	discordAuthorizeURL = "https://discord.com/oauth2/authorize"
	discordTokenURL     = "https://discord.com/api/oauth2/token"
	discordUserURL      = "https://discord.com/api/v10/users/@me"
	discordListen       = "127.0.0.1:51234"
	discordPath         = "/callback"
	discordRedirectURI  = "http://" + discordListen + discordPath
	discordBodyLimit    = 32 << 10
)

var (
	discordCode     = regexp.MustCompile(`^[!-~]+$`)
	discordVerifier = regexp.MustCompile(`^[a-zA-Z0-9._~-]{43,128}$`)
	discordBearer   = regexp.MustCompile(`^[a-zA-Z0-9._~+/-]+=*$`)
	errDiscordAuth  = errors.New("Discord sign-in could not be verified")
	discordHTTPS    = &http.Transport{
		TLSHandshakeTimeout:    5 * time.Second,
		ResponseHeaderTimeout:  8 * time.Second,
		MaxResponseHeaderBytes: 16 << 10,
		IdleConnTimeout:        time.Minute,
		MaxConnsPerHost:        8,
		DisableCompression:     true,
	}
)

// Snowflakes arrive as canonical, unsigned decimal strings. Never pass an ID
// through a JSON number or a display name before looking up the account.
func validDiscordID(id string) bool {
	if len(id) == 0 || len(id) > 20 || id[0] == '0' {
		return false
	}
	_, err := strconv.ParseUint(id, 10, 64)
	return err == nil
}

func validDiscordCode(code string) bool {
	return len(code) <= 512 && discordCode.MatchString(code)
}

type discordProvider struct {
	clientID  string
	transport http.RoundTripper // Tests can answer the fixed HTTPS requests in memory.
}

func (p discordProvider) identify(ctx context.Context, code, verifier string) (string, error) {
	return p.identifyAccount(ctx, code, verifier, nil)
}

type discordUser struct {
	ID            string `json:"id"`
	Username      string `json:"username"`
	Avatar        string `json:"avatar"`
	Discriminator string `json:"discriminator"`
}

// A provider username may narrow a private grant but can never identify a
// character on its own. Never forward the username or token to the client.
func (p discordProvider) identifyAccount(ctx context.Context, code, verifier string, profile *discordUser) (string, error) {
	if !validDiscordID(p.clientID) || !validDiscordCode(code) || !discordVerifier.MatchString(verifier) {
		return "", errDiscordAuth
	}
	ctx, cancel := context.WithTimeout(ctx, 10*time.Second)
	defer cancel()
	client := &http.Client{
		Transport:     p.transport,
		CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse },
	}
	if client.Transport == nil {
		client.Transport = discordHTTPS
	}
	form := url.Values{
		"client_id":     {p.clientID},
		"grant_type":    {"authorization_code"},
		"redirect_uri":  {discordRedirectURI},
		"code":          {code},
		"code_verifier": {verifier},
	}
	req, err := http.NewRequestWithContext(ctx, http.MethodPost, discordTokenURL, strings.NewReader(form.Encode()))
	if err != nil {
		return "", errDiscordAuth
	}
	req.Header.Set("Content-Type", "application/x-www-form-urlencoded")
	var token struct {
		Access string `json:"access_token"`
		Type   string `json:"token_type"`
		Scope  string `json:"scope"`
	}
	if !discordResponse(client, req, &token) || token.Scope != "identify" || token.Type != "Bearer" ||
		len(token.Access) > 4096 || !discordBearer.MatchString(token.Access) {
		return "", errDiscordAuth
	}
	req, err = http.NewRequestWithContext(ctx, http.MethodGet, discordUserURL, nil)
	if err != nil {
		return "", errDiscordAuth
	}
	req.Header.Set("Authorization", "Bearer "+token.Access)
	var user discordUser
	if !discordResponse(client, req, &user) || !validDiscordID(user.ID) {
		return "", errDiscordAuth
	}
	if profile != nil {
		*profile = user
	}
	return user.ID, nil
}

func discordResponse(client *http.Client, req *http.Request, dst any) bool {
	req.Header.Set("User-Agent", "DiscordBot (https://github.com/neotions/birch, 1.0)")
	req.Header.Set("Accept", "application/json")
	resp, err := client.Do(req)
	if err != nil {
		return false
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK || resp.ContentLength > discordBodyLimit {
		return false
	}
	body, err := io.ReadAll(io.LimitReader(resp.Body, discordBodyLimit+1))
	return err == nil && len(body) <= discordBodyLimit && json.Unmarshal(body, dst) == nil
}

type discordCallback struct {
	state string
	used  atomic.Bool
	done  chan string // Empty on denial. Only the first matching callback may send.
}

func (c *discordCallback) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	w.Header().Set("Cache-Control", "no-store")
	w.Header().Set("Referrer-Policy", "no-referrer")
	w.Header().Set("Content-Security-Policy", "default-src 'none'; frame-ancestors 'none'")
	w.Header().Set("Content-Type", "text/plain; charset=utf-8")
	w.Header().Set("X-Content-Type-Options", "nosniff")
	if r.Method != http.MethodGet || r.Host != discordListen || r.URL.IsAbs() ||
		r.URL.EscapedPath() != discordPath || len(r.URL.RawQuery) > 4096 || r.ContentLength != 0 {
		w.WriteHeader(http.StatusBadRequest)
		return
	}
	q, err := url.ParseQuery(r.URL.RawQuery)
	success := len(q["code"]) == 1 && validDiscordCode(q.Get("code")) && !q.Has("error")
	denied := len(q["error"]) == 1 && q.Get("error") != "" && !q.Has("code")
	if err != nil || len(q["state"]) != 1 ||
		subtle.ConstantTimeCompare([]byte(q.Get("state")), []byte(c.state)) != 1 ||
		(!success && !denied) || !c.used.CompareAndSwap(false, true) {
		w.WriteHeader(http.StatusBadRequest)
		return
	}
	if denied {
		_, _ = io.WriteString(w, "Discord sign-in cancelled. You can close this tab.")
	} else {
		_, _ = io.WriteString(w, "Return to "+gameTitle+" to finish signing in. You can close this tab.")
	}
	c.done <- q.Get("code")
}

// The verifier stays with the account service. Open the browser only once
// this process owns the exact loopback redirect registered with Discord.
func browserCode(ctx context.Context, clientID, challenge string, open func(string) error) (string, error) {
	if !validDiscordID(clientID) || len(challenge) != 43 || open == nil {
		return "", errDiscordAuth
	}
	digest, err := rawURL.DecodeString(challenge)
	if err != nil || len(digest) != 32 {
		return "", errDiscordAuth
	}
	ctx, cancel := context.WithTimeout(ctx, 2*time.Minute)
	defer cancel()
	if err := ctx.Err(); err != nil {
		return "", err
	}
	callback := &discordCallback{
		state: randomString(32),
		done:  make(chan string, 1),
	}
	listener, err := net.Listen("tcp4", discordListen)
	if err != nil {
		return "", errors.New("Discord sign-in requires local port 51234")
	}
	server := &http.Server{
		Handler:           callback,
		ReadHeaderTimeout: 5 * time.Second,
		ReadTimeout:       5 * time.Second,
		WriteTimeout:      5 * time.Second,
		MaxHeaderBytes:    8 << 10,
		ErrorLog:          log.New(io.Discard, "", 0),
	}
	server.SetKeepAlivesEnabled(false)
	stopped := make(chan struct{})
	defer func() {
		_ = server.Close()
		<-stopped
	}()
	go func() {
		_ = server.Serve(listener)
		close(stopped)
	}()
	query := url.Values{
		"client_id":             {clientID},
		"redirect_uri":          {discordRedirectURI},
		"response_type":         {"code"},
		"scope":                 {"identify"},
		"state":                 {callback.state},
		"code_challenge_method": {"S256"},
		"code_challenge":        {challenge},
	}
	if err := open(discordAuthorizeURL + "?" + query.Encode()); err != nil {
		return "", errors.New("Could not open the Discord sign-in page")
	}
	select {
	case <-ctx.Done():
		return "", ctx.Err()
	case <-stopped:
		return "", errors.New("Discord sign-in listener stopped")
	case code := <-callback.done:
		// Let the browser receive the neutral response before closing its socket.
		drain, stop := context.WithTimeout(ctx, time.Second)
		defer stop()
		_ = server.Shutdown(drain)
		if err := ctx.Err(); err != nil {
			return "", err
		}
		if code == "" {
			return "", errors.New("Discord sign-in cancelled")
		}
		return code, nil
	}
}
