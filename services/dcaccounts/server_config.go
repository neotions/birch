package main

import (
	"bytes"
	"context"
	"crypto/ed25519"
	"crypto/rand"
	"crypto/sha256"
	"encoding/json"
	"errors"
	"io"
	"net"
	"net/netip"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"
)

const (
	defaultServerAddress = "dangerous-cavern.squadserver.net:38120"
	serverSeedFile       = "server.ed25519"
)

var (
	errServerConfig = errors.New("Check multiplayer.json beside the game. It must contain the public server address, application ID and fingerprint.")
	errServerKey    = errors.New("The private server identity is missing or does not match multiplayer.json. Restore the host's original private server folder.")
)

// This is the entire distributable configuration. The host proves ownership
// of the pinned public key on every connection, independent of DNS or address.
type serverConfig struct {
	Address     string `json:"address"`
	ClientID    string `json:"client_id"`
	Fingerprint string `json:"fingerprint"`
}

func (c serverConfig) pin() [sha256.Size]byte {
	var pin [sha256.Size]byte
	if b, err := rawURL.DecodeString(c.Fingerprint); err == nil && len(b) == len(pin) {
		copy(pin[:], b)
	}
	return pin
}

func (c serverConfig) port() uint16 {
	_, raw, _ := net.SplitHostPort(c.Address)
	p, err := strconv.ParseUint(raw, 10, 16)
	if err != nil || strconv.FormatUint(p, 10) != raw {
		return 0
	}
	return uint16(p)
}

func (c serverConfig) validAddress() bool {
	host, port, err := net.SplitHostPort(c.Address)
	if err != nil || c.port() == 0 || len(host) > 253 || host+":"+port != c.Address {
		return false
	}
	if ip, err := netip.ParseAddr(host); err == nil {
		return validIP(ip)
	}
	// Reject URLs, empty labels, and ambiguous numeric forms such as 127.1.
	if strings.Trim(host, "0123456789.") == "" {
		return false
	}
	for _, label := range strings.Split(host, ".") {
		if len(label) == 0 || len(label) > 63 || label[0] == '-' || label[len(label)-1] == '-' {
			return false
		}
		for _, ch := range label {
			if !(ch == '-' || ch >= 'a' && ch <= 'z' || ch >= 'A' && ch <= 'Z' || ch >= '0' && ch <= '9') {
				return false
			}
		}
	}
	return true
}

func (c serverConfig) valid() bool {
	return c.ClientID == defaultDiscordID && c.validAddress() &&
		len(c.Fingerprint) == 43 && c.pin() != [sha256.Size]byte{}
}

func readServerFile(path string, max int64) ([]byte, error) {
	info, err := os.Lstat(path)
	if err != nil || !info.Mode().IsRegular() || info.Size() > max {
		return nil, errServerConfig
	}
	f, err := os.Open(path)
	if err != nil {
		return nil, errServerConfig
	}
	defer f.Close()
	b, err := io.ReadAll(io.LimitReader(f, max+1))
	if err != nil || int64(len(b)) > max {
		return nil, errServerConfig
	}
	return b, nil
}

func loadServerConfig(path string) (serverConfig, error) {
	data, err := readServerFile(path, 2048)
	if err != nil {
		return serverConfig{}, err
	}
	// Require each public field exactly once, including its spelling. Never
	// silently accept duplicate pins or a private key copied into the JSON.
	var c serverConfig
	fields := map[string]*string{"address": &c.Address, "client_id": &c.ClientID, "fingerprint": &c.Fingerprint}
	d := json.NewDecoder(bytes.NewReader(data))
	if tok, _ := d.Token(); tok != json.Delim('{') {
		return serverConfig{}, errServerConfig
	}
	for d.More() {
		tok, _ := d.Token()
		name, _ := tok.(string)
		field := fields[name]
		if field == nil || d.Decode(field) != nil {
			return serverConfig{}, errServerConfig
		}
		delete(fields, name)
	}
	end, err := d.Token()
	if end != json.Delim('}') || err != nil || len(fields) != 0 || !c.valid() {
		return serverConfig{}, errServerConfig
	}
	if _, err := d.Token(); err != io.EOF {
		return serverConfig{}, errServerConfig
	}
	return c, nil
}

func serverKeyPin(key ed25519.PrivateKey) [sha256.Size]byte {
	return sha256.Sum256(key.Public().(ed25519.PublicKey))
}

func readServerKey(dir string) (ed25519.PrivateKey, error) {
	if dir == "" {
		return nil, errServerKey
	}
	seed, err := readServerFile(filepath.Join(dir, serverSeedFile), ed25519.SeedSize)
	if err != nil || len(seed) != ed25519.SeedSize || bytes.Equal(seed, make([]byte, ed25519.SeedSize)) {
		return nil, errServerKey
	}
	return ed25519.NewKeyFromSeed(seed), nil
}

func (c serverConfig) hostKey(dir string) (ed25519.PrivateKey, error) {
	key, err := readServerKey(dir)
	if err != nil || !c.valid() || serverKeyPin(key) != c.pin() {
		return nil, errServerKey
	}
	return key, nil
}

func writeNewServerFile(path string, data []byte, mode os.FileMode) error {
	f, err := os.OpenFile(path, os.O_WRONLY|os.O_CREATE|os.O_EXCL, mode)
	if err != nil {
		return err
	}
	_, err = f.Write(data)
	if err == nil {
		err = f.Sync()
	}
	if closeErr := f.Close(); err != nil || closeErr != nil {
		_ = os.Remove(path)
		return errServerConfig
	}
	return nil
}

// Only explicit setup can create a private identity. A second setup can
// publish another copy of the public data but must not rotate a server key.
func prepareServer(privateDir, configPath, address string) (serverConfig, error) {
	if privateDir == "" || configPath == "" || strings.EqualFold(filepath.Base(configPath), serverSeedFile) {
		return serverConfig{}, errServerConfig
	}
	if _, err := os.Lstat(configPath); !errors.Is(err, os.ErrNotExist) {
		c, err := loadServerConfig(configPath)
		if err != nil || (address != "" && address != c.Address) {
			return serverConfig{}, errServerConfig
		}
		_, err = c.hostKey(privateDir)
		return c, err
	}
	if address == "" {
		address = defaultServerAddress
	}
	c := serverConfig{Address: address, ClientID: defaultDiscordID}
	if !c.validAddress() {
		return serverConfig{}, errServerConfig
	}
	path := filepath.Join(privateDir, serverSeedFile)
	if _, err := os.Lstat(path); errors.Is(err, os.ErrNotExist) {
		var seed [ed25519.SeedSize]byte
		rand.Read(seed[:])
		if os.MkdirAll(privateDir, 0700) != nil || writeNewServerFile(path, seed[:], 0600) != nil {
			return serverConfig{}, errServerKey
		}
	}
	key, err := readServerKey(privateDir)
	if err != nil {
		return serverConfig{}, err
	}
	pin := serverKeyPin(key)
	c.Fingerprint = rawURL.EncodeToString(pin[:])
	data, err := json.MarshalIndent(c, "", "  ")
	if err != nil || writeNewServerFile(configPath, append(data, '\n'), 0644) != nil {
		return serverConfig{}, errServerConfig
	}
	return c, nil
}

func (c serverConfig) resolve(ctx context.Context, privateDir string) (netip.AddrPort, error) {
	return c.resolveWith(ctx, privateDir, net.DefaultResolver.LookupNetIP)
}

func (c serverConfig) resolveWith(ctx context.Context, privateDir string,
	lookup func(context.Context, string, string) ([]netip.Addr, error)) (netip.AddrPort, error) {
	if !c.valid() {
		return netip.AddrPort{}, errServerConfig
	}
	if _, err := c.hostKey(privateDir); err == nil {
		return netip.AddrPortFrom(netip.MustParseAddr(loopback), c.port()), nil
	}
	host, _, _ := net.SplitHostPort(c.Address)
	if ip, err := netip.ParseAddr(host); err == nil {
		return netip.AddrPortFrom(ip, c.port()), nil
	}
	ctx, cancel := context.WithTimeout(ctx, 5*time.Second)
	defer cancel()
	ips, err := lookup(ctx, "ip4", host)
	if err == nil {
		for _, ip := range ips {
			if validIP(ip) {
				return netip.AddrPortFrom(ip, c.port()), nil
			}
		}
	}
	return netip.AddrPort{}, errors.New("Could not resolve the multiplayer server's IPv4 address.")
}
