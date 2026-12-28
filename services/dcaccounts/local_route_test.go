package main

import (
	"context"
	"net"
	"net/netip"
	"testing"
	"time"
)

func TestLocalRouteScope(t *testing.T) {
	cfg := serverConfig{Address: defaultServerAddress}
	public := netip.MustParseAddrPort("192.0.2.2:38121")
	if (cfg.clientParty(public).localHost != "") != !persistentCharacters {
		t.Fatal("only the Bit Titans default gateway should use local discovery")
	}
	for _, addr := range []string{"127.0.0.1:38121", "192.168.1.2:38121"} {
		if cfg.clientParty(netip.MustParseAddrPort(addr)).localHost != "" {
			t.Fatal("already local")
		}
	}
	cfg.Address = "custom.example:38121"
	if cfg.clientParty(public).localHost != "" {
		t.Fatal("custom gateway")
	}
}

func TestLocalRoute(t *testing.T) {
	p := party{address: netip.MustParseAddrPort("192.0.2.2:38121"), localHost: "server.local"}
	local := netip.MustParseAddrPort("192.168.1.2:38121")
	for _, test := range []string{"public", "stalled", "refused", "wrong-pin", "nonprivate"} {
		t.Run(test, func(t *testing.T) {
			ctx, cancel := context.WithTimeout(context.Background(), time.Second)
			defer cancel()
			client, peer := net.Pipe()
			defer client.Close()
			defer peer.Close()
			lookup := func(context.Context, string, string) ([]netip.Addr, error) {
				if test == "public" {
					t.Error("unexpected local lookup")
				}
				if test == "nonprivate" {
					return []netip.Addr{netip.MustParseAddr("203.0.113.1")}, nil
				}
				return []netip.Addr{local.Addr()}, nil
			}
			dial := func(ctx context.Context, addr netip.AddrPort) (net.Conn, error) {
				if addr == p.address && test == "stalled" {
					<-ctx.Done()
					return nil, ctx.Err()
				}
				if (addr == p.address && test == "public") || (addr == local && (test == "stalled" || test == "refused")) {
					return client, nil
				}
				if addr != p.address && addr != local {
					t.Error("unexpected route")
				}
				return nil, errConnect
			}
			got, err := p.dialWithLocal(ctx, lookup, dial, 50*time.Millisecond)
			if test == "wrong-pin" || test == "nonprivate" {
				if got != nil || err == nil {
					t.Fatal("accepted failed route")
				}
			} else if got != client || err != nil {
				t.Fatal("no working route", err)
			}
		})
	}
}
