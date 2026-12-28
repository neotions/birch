package main

import (
	"bufio"
	"context"
	"crypto/ed25519"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"crypto/tls"
	"crypto/x509"
	"encoding/base64"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"math/big"
	"net"
	"net/netip"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"
)

const (
	partyPrefix      = "dc-party://v1/"
	handshakeTimeout = 8 * time.Second
	loginTimeout     = 150 * time.Second
	maxLine          = 1024
	serverName       = "party.dangerous-cavern.invalid"
)

var (
	rawURL      = base64.RawURLEncoding.Strict()
	errProtocol = errors.New("This party did not answer as expected.")
	errInvite   = errors.New("Paste the complete party invite from this host.")
	errConnect  = errors.New("Cannot reach the multiplayer server. Check that it is running and try again.")
)

type party struct {
	address   netip.AddrPort
	pin       [sha256.Size]byte
	key       string
	localHost string
}

func (p party) invite(address netip.Addr) string {
	return partyPrefix + netip.AddrPortFrom(address, p.address.Port()).String() + "/" + rawURL.EncodeToString(p.pin[:]) + "/" + p.key
}

func parseParty(s string) (party, error) {
	var p party
	if !strings.HasPrefix(s, partyPrefix) || len(s) > 128 || strings.ContainsAny(s, "\r\n\t ") {
		return p, errInvite
	}
	parts := strings.Split(s[len(partyPrefix):], "/")
	if len(parts) == 4 && (parts[3] == "discord" || parts[3] == "guest") {
		parts = parts[:3]
	}
	if len(parts) != 3 {
		return p, errInvite
	}
	addr, err := netip.ParseAddrPort(parts[0])
	if err != nil || !validIP(addr.Addr()) || addr.Port() == 0 || addr.String() != parts[0] {
		return p, errInvite
	}
	pin, err := rawURL.DecodeString(parts[1])
	if err != nil || len(pin) != len(p.pin) {
		return p, errInvite
	}
	secret, err := rawURL.DecodeString(parts[2])
	if err != nil || len(secret) != 16 {
		return p, errInvite
	}
	copy(p.pin[:], pin)
	p.address = addr
	p.key = parts[2]
	return p, nil
}

func validIP(ip netip.Addr) bool {
	return ip.Is4() && !ip.IsUnspecified() && !ip.IsMulticast() && ip.String() != "255.255.255.255"
}

func randomString(size int) string {
	b := make([]byte, size)
	rand.Read(b)
	return rawURL.EncodeToString(b)
}

// The demo server keeps its Ed25519 key across launches. Test and local
// invite sessions get an ephemeral key. The certificate itself can rotate.
func sessionTLS() (*tls.Config, [sha256.Size]byte, error) {
	_, key, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		return nil, [sha256.Size]byte{}, err
	}
	return serverTLS(key)
}

func serverTLS(key ed25519.PrivateKey) (*tls.Config, [sha256.Size]byte, error) {
	var empty [sha256.Size]byte
	pub := key.Public().(ed25519.PublicKey)
	now := time.Now()
	template := &x509.Certificate{
		SerialNumber: big.NewInt(1), DNSNames: []string{serverName},
		NotBefore: now.Add(-5 * time.Minute), NotAfter: now.AddDate(1, 0, 0),
		KeyUsage:    x509.KeyUsageDigitalSignature,
		ExtKeyUsage: []x509.ExtKeyUsage{x509.ExtKeyUsageServerAuth},
	}
	der, err := x509.CreateCertificate(rand.Reader, template, template, pub, key)
	if err != nil {
		return nil, empty, err
	}
	cfg := &tls.Config{MinVersion: tls.VersionTLS13, Certificates: []tls.Certificate{{Certificate: [][]byte{der}, PrivateKey: key}}}
	return cfg, sha256.Sum256(pub), nil
}

func (p party) dial(ctx context.Context) (net.Conn, error) {
	dialer := &tls.Dialer{NetDialer: &net.Dialer{Timeout: handshakeTimeout}, Config: &tls.Config{
		MinVersion: tls.VersionTLS13,
		// The packaged config pins the server public key, even when
		// DNS or the server certificate changes between connections.
		InsecureSkipVerify: true, // Verified by VerifyConnection below.
		VerifyConnection: func(s tls.ConnectionState) error {
			if len(s.PeerCertificates) != 1 {
				return errInvite
			}
			cert := s.PeerCertificates[0]
			key, ok := cert.PublicKey.(ed25519.PublicKey)
			if !ok || sha256.Sum256(key) != p.pin {
				return errInvite
			}
			roots := x509.NewCertPool()
			roots.AddCert(cert)
			_, err := cert.Verify(x509.VerifyOptions{Roots: roots, DNSName: serverName})
			return err
		},
	}}
	dial := func(ctx context.Context, addr netip.AddrPort) (net.Conn, error) {
		return dialer.DialContext(ctx, "tcp4", addr.String())
	}
	if p.localHost != "" {
		return p.dialWithLocal(ctx, net.DefaultResolver.LookupNetIP, dial, 350*time.Millisecond)
	}
	c, err := dial(ctx, p.address)
	if err != nil {
		return nil, errConnect
	}
	return c, nil
}

// Give the public route a head start. On networks without NAT loopback,
// race it against the local name using the same pinned TLS handshake.
// No application data is sent until a single connection wins.
func (p party) dialWithLocal(parent context.Context,
	lookup func(context.Context, string, string) ([]netip.Addr, error),
	dial func(context.Context, netip.AddrPort) (net.Conn, error), delay time.Duration) (net.Conn, error) {
	ctx, cancel := context.WithTimeout(parent, handshakeTimeout)
	defer cancel()
	results := make(chan net.Conn)
	attempt := func(local bool) {
		addr := p.address
		if local {
			addr = netip.AddrPort{}
			ips, err := lookup(ctx, "ip4", p.localHost)
			for _, ip := range ips {
				if err == nil && ip.Is4() && ip.IsPrivate() {
					addr = netip.AddrPortFrom(ip, p.address.Port())
					break
				}
			}
		}
		var conn net.Conn
		if addr.IsValid() && ctx.Err() == nil {
			if c, err := dial(ctx, addr); err == nil {
				conn = c
			}
		}
		select {
		case results <- conn:
		case <-ctx.Done():
			if conn != nil {
				conn.Close()
			}
		}
	}
	go attempt(false)
	timer := time.NewTimer(delay)
	defer timer.Stop()
	pending := 1
	select {
	case conn := <-results:
		if conn != nil {
			return conn, nil
		}
		pending = 0
	case <-timer.C:
	case <-ctx.Done():
		return nil, errConnect
	}
	go attempt(true)
	for i := 0; i <= pending; i++ {
		select {
		case conn := <-results:
			if conn != nil {
				return conn, nil
			}
		case <-ctx.Done():
			return nil, errConnect
		}
	}
	return nil, errConnect
}

func (p party) authorize(key string) bool {
	return subtle.ConstantTimeCompare([]byte(key), []byte(p.key)) == 1
}

func readLine(reader *bufio.Reader) (string, error) {
	b, err := reader.ReadSlice('\n')
	if errors.Is(err, io.EOF) && len(b) == 0 {
		return "", io.EOF
	}
	if err != nil || len(b) > maxLine {
		return "", errProtocol
	}
	s := strings.TrimSuffix(string(b[:len(b)-1]), "\r")
	if strings.ContainsAny(s, "\r\x00") {
		return "", errProtocol
	}
	return s, nil
}

// Limit unauthenticated clients before TLS allocates per-peer state. Cancellation
// closes the listener and every active tunnel, including a blocked read.
func serve(ctx context.Context, listener net.Listener, allowed func(netip.Addr) bool, limit int, handle func(net.Conn)) error {
	var work sync.WaitGroup
	slots := make(chan struct{}, limit)
	ctx, cancel := context.WithCancel(ctx)
	stop := context.AfterFunc(ctx, func() { listener.Close() })
	defer func() { cancel(); listener.Close(); stop(); work.Wait() }()
	for {
		conn, err := listener.Accept()
		if err != nil {
			if ctx.Err() != nil {
				return nil
			}
			return fmt.Errorf("party listener: %w", err)
		}
		if allowed != nil && !allowed(conn.RemoteAddr().(*net.TCPAddr).AddrPort().Addr().Unmap()) {
			conn.Close()
			continue
		}
		select {
		case slots <- struct{}{}:
			work.Add(1)
			go func() {
				defer work.Done()
				defer func() { <-slots }()
				defer conn.Close()
				stop := context.AfterFunc(ctx, func() { conn.Close() })
				defer stop()
				handle(conn)
			}()
		default:
			conn.Close()
		}
	}
}

var relayTrace = sync.OnceValue(func() *os.File {
	dir := os.Getenv("BIRCH_CAVERN_TRACE_DIR")
	if !filepath.IsAbs(dir) {
		return nil
	}
	file, _ := os.CreateTemp(dir, "relay-*.log")
	return file
})

var relayTraceSlots = make(chan struct{}, 4096)

// The optional first frame contains a temporary correlation number. Peek at
// the header first so a legacy frame's credentials never enter a trace.
func connectionNumber(r *bufio.Reader) uint64 {
	header, err := r.Peek(8)
	if err != nil || binary.LittleEndian.Uint16(header[0:2]) != 0xB106 ||
		binary.LittleEndian.Uint16(header[2:4]) != 1 || binary.LittleEndian.Uint16(header[4:6]) != 18 ||
		binary.LittleEndian.Uint16(header[6:8]) != 8 {
		return 0
	}
	frame, err := r.Peek(16)
	if err != nil {
		return 0
	}
	return binary.LittleEndian.Uint64(frame[8:16])
}

func traceRelay(edge string, number uint64, event string) {
	if number == 0 || relayTrace() == nil {
		return
	}
	select {
	case relayTraceSlots <- struct{}{}:
		fmt.Fprintf(relayTrace(), "%d %s %d %s\n", time.Now().UnixMilli(), edge, number, event)
	default:
	}
}

func relayEnd(err error) string {
	switch {
	case err == nil || errors.Is(err, io.EOF):
		return "eof"
	case errors.Is(err, net.ErrClosed):
		return "closed"
	case errors.Is(err, os.ErrDeadlineExceeded):
		return "timeout"
	default:
		return "io"
	}
}

// Forward any bytes already buffered while reading the control line or
// looking for the optional correlation frame. Record the first copy to end
// before forcing the other one to close.
func relay(a net.Conn, fromA io.Reader, b net.Conn, edge string, number uint64, stats *relayStats) {
	type result struct {
		outbound bool
		err      error
	}
	done := make(chan result, 2)
	var toA, toB io.Writer = a, b
	if stats != nil {
		stats.begin(a, b)
		toA, toB = &stats.toClient, &stats.toHost
	}
	go func() {
		_, err := io.Copy(toB, fromA)
		done <- result{true, err}
	}()
	go func() {
		_, err := io.Copy(toA, b)
		done <- result{false, err}
	}()
	first := <-done
	end := time.Now()
	a.Close()
	b.Close()
	<-done
	direction := "inbound-"
	if first.outbound {
		direction = "outbound-"
	}
	traceRelay(edge, number, direction+relayEnd(first.err))
	if stats != nil {
		stats.finish(first.outbound, first.err, end)
	}
}
