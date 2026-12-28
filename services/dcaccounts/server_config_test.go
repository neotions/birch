package main

import (
	"bytes"
	"context"
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/json"
	"errors"
	"net/netip"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

func newTestServerConfig(t *testing.T) (string, string, serverConfig) {
	t.Helper()
	dir := filepath.Join(t.TempDir(), "Server")
	path := filepath.Join(t.TempDir(), publicSettings)
	c, err := prepareServer(dir, path, "")
	if err != nil {
		t.Fatal(err)
	}
	return dir, path, c
}

func TestServerConfigSetupPublishesOnlyThePinnedIdentity(t *testing.T) {
	dir, path, c := newTestServerConfig(t)
	want := "dangerous-cavern.squadserver.net:38120"
	wantClientID := "1581133885113114736"
	if gameFolder == "BitTitan" {
		want = "bit-titans.squadserver.net:38121"
		wantClientID = "1583534967881736416"
	}
	if c.Address != want || c.port() != defaultPort || c.ClientID != wantClientID {
		t.Fatal("unexpected multiplayer defaults")
	}
	seedPath := filepath.Join(dir, serverSeedFile)
	seed, err := os.ReadFile(seedPath)
	if err != nil || len(seed) != ed25519.SeedSize {
		t.Fatal("expected a private Ed25519 seed")
	}
	if info, err := os.Stat(seedPath); err != nil || (runtime.GOOS != "windows" && info.Mode().Perm()&0077 != 0) {
		t.Fatal("private seed permissions")
	}
	key, err := c.hostKey(dir)
	if err != nil || !bytes.Equal(key.Seed(), seed) || c.pin() != sha256.Sum256(key.Public().(ed25519.PublicKey)) {
		t.Fatal("fingerprint does not pin the raw Ed25519 public key")
	}
	_, pin, err := serverTLS(key)
	if err != nil || c.pin() != pin {
		t.Fatal("TLS server and public configuration disagree")
	}
	b, err := os.ReadFile(path)
	var fields map[string]string
	if err != nil || json.Unmarshal(b, &fields) != nil || len(fields) != 3 || fields["address"] != c.Address ||
		fields["client_id"] != c.ClientID || fields["fingerprint"] != c.Fingerprint ||
		bytes.Contains(b, seed) || strings.Contains(string(b), rawURL.EncodeToString(seed)) {
		t.Fatal("only public settings may be distributed")
	}
	if files, err := os.ReadDir(filepath.Dir(path)); err != nil || len(files) != 1 {
		t.Fatal("setup wrote unexpected files beside the game")
	}
	if loaded, err := loadServerConfig(path); err != nil || loaded != c {
		t.Fatal("packaged config did not round-trip")
	}
	copyPath := filepath.Join(t.TempDir(), "multiplayer.json")
	copied, err := prepareServer(dir, copyPath, "127.0.0.1:49763")
	if err != nil || copied.pin() != pin || copied.port() != 49763 {
		t.Fatal("setting up another copy rotated the private identity")
	}
	if repeated, err := prepareServer(dir, copyPath, ""); err != nil || repeated != copied {
		t.Fatal("repeat setup discarded an edited address")
	}
}

func TestServerConfigRefusesToCreateOrReplaceMissingOrMismatchedHostKeys(t *testing.T) {
	dir, path, c := newTestServerConfig(t)
	other, _, _ := newTestServerConfig(t)
	if _, err := c.hostKey(other); err == nil {
		t.Fatal("another host's key matched")
	}
	seed := filepath.Join(dir, serverSeedFile)
	if err := os.Remove(seed); err != nil {
		t.Fatal(err)
	}
	if _, err := c.hostKey(dir); err == nil {
		t.Fatal("host silently regenerated the key")
	}
	if _, err := prepareServer(dir, path, ""); err == nil {
		t.Fatal("setup silently replaced an existing public identity")
	}
	if _, err := os.Stat(seed); !errors.Is(err, os.ErrNotExist) {
		t.Fatal("private key created without a fresh setup")
	}
	if err := os.WriteFile(seed, []byte("damaged"), 0600); err != nil {
		t.Fatal(err)
	}
	if _, err := prepareServer(dir, filepath.Join(t.TempDir(), "multiplayer.json"), ""); err == nil {
		t.Fatal("setup replaced a damaged private seed")
	}
	if b, err := os.ReadFile(seed); err != nil || string(b) != "damaged" {
		t.Fatal("original private bytes changed")
	}
}

func TestServerConfigRejectsInvalidPublicSettingsAndPreservesOriginals(t *testing.T) {
	dir, path, c := newTestServerConfig(t)
	b, _ := json.Marshal(c)
	valid := string(b)
	for _, bad := range []string{
		"unrelated file", "{}", valid + "{}", strings.Repeat(" ", 2048) + valid,
		strings.Replace(valid, c.ClientID, "12345678", 1),
		strings.Replace(valid, c.Fingerprint, "invalid", 1),
		strings.Replace(valid, c.Fingerprint, c.Fingerprint+"=", 1),
		`{"private_key":"never",` + valid[1:], `{"address":"example.org:1",` + valid[1:],
	} {
		if err := os.WriteFile(path, []byte(bad), 0644); err != nil {
			t.Fatal(err)
		}
		if _, err := loadServerConfig(path); err == nil {
			t.Fatal("invalid public settings accepted")
		}
		if _, err := prepareServer(dir, path, ""); err == nil {
			t.Fatal("setup overwrote an unrecognized file")
		}
		if data, err := os.ReadFile(path); err != nil || string(data) != bad {
			t.Fatal("existing file changed")
		}
	}
	for _, address := range []string{
		":38120", "example.com", "example.com:0", "example.com:65536", "example.com:01", "host..org:1",
		"bad host:123", "-bad.com:2", "https://example.org:2", "user@example.org:2", "[::1]:2", "127.1:2",
		"0.0.0.0:2", "255.255.255.255:2", "239.0.0.1:2", "999.1.1.1:2",
	} {
		c.Address = address
		if c.valid() {
			t.Errorf("accepted invalid address %q", address)
		}
	}
}

func TestServerConfigResolvesIPv4AndUsesLoopbackOnlyForMatchingHost(t *testing.T) {
	dir, _, c := newTestServerConfig(t)
	other, _, _ := newTestServerConfig(t)
	queries := 0
	dns := func(ctx context.Context, network, host string) ([]netip.Addr, error) {
		queries++
		if _, ok := ctx.Deadline(); !ok || network != "ip4" || host != strings.Split(defaultServerAddress, ":")[0] {
			t.Fatal("unexpected or unbounded DNS request")
		}
		return []netip.Addr{netip.IPv6Loopback(), netip.IPv4Unspecified(), netip.MustParseAddr("192.0.2.19")}, nil
	}
	local, err := c.resolveWith(context.Background(), dir, dns)
	if err != nil || local != netip.AddrPortFrom(netip.MustParseAddr("127.0.0.1"), defaultPort) || queries != 0 {
		t.Fatal("matching host must bypass public DNS")
	}
	for _, clientDir := range []string{other, filepath.Join(t.TempDir(), "empty")} {
		remote, err := c.resolveWith(context.Background(), clientDir, dns)
		if err != nil || remote != netip.AddrPortFrom(netip.MustParseAddr("192.0.2.19"), defaultPort) {
			t.Fatal("client must use the public server address")
		}
	}
	c.Address = "127.0.0.1:49763"
	direct, err := c.resolveWith(context.Background(), other, dns)
	if err != nil || direct.String() != c.Address || queries != 2 {
		t.Fatal("literal IPv4 must bypass DNS")
	}
}
