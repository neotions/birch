package main

import (
	"io"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const valid = `product=dangerous-cavern
version=0.4.2.1
birch=0.6.4.1
packs=brook11-knockwater5
utc=2026-12-12T06:00:00Z
build=11223344
exit=1
exception=0
module=unknown
offset=0
mode=solo
room=fishery
focus=ned
events=start,load-game,fishery,ned,interact,exception
`

func TestTerrainPatchVersions(t *testing.T) {
	report := strings.NewReplacer("0.4.2.1", "0.4.5.1", "0.6.4.1", "0.6.5.1",
		"brook11-knockwater5", "brook12-knockwater6").Replace(valid)
	if !schema.MatchString(report) || schema.MatchString(strings.Replace(report, "0.6.5.1", "0.6.5", 1)) {
		t.Fatal("unexpected game and engine version pairing")
	}
}

func TestHillsidePack(t *testing.T) {
	for _, version := range []string{"0.4.6.1", "0.4.6.2", "0.4.6.3"} {
		report := strings.NewReplacer("0.4.2.1", version, "0.6.4.1", "0.6.6",
			"brook11-knockwater5", "brook14-knockwater6").Replace(valid)
		if !schema.MatchString(report) || schema.MatchString(strings.Replace(report, "brook14", "brook13", 1)) {
			t.Fatalf("unexpected hillside pack pairing for %s", version)
		}
	}
}

func TestFieldEquipmentPair(t *testing.T) {
	for _, version := range []string{"0.4.8", "0.4.8.1"} {
		report := strings.NewReplacer("0.4.2.1", version, "0.6.4.1", "0.6.8",
			"brook11-knockwater5", "brook14-knockwater6").Replace(valid)
		if !schema.MatchString(report) || schema.MatchString(strings.Replace(report, "0.6.8", "0.6.6", 1)) {
			t.Fatalf("unexpected field equipment version pairing for %s", version)
		}
	}
}

func TestReport(t *testing.T) {
	if !schema.MatchString(strings.Replace(valid, "0.4.2.1", "0.4.3", 1)) {
		t.Fatal("current release rejected")
	}
	c := &collector{dir: t.TempDir()}
	s := httptest.NewTLSServer(c)
	defer s.Close()
	send := func(body string, status int) string {
		t.Helper()
		r, err := s.Client().Post(s.URL+"/v1/reports", "text/plain", strings.NewReader(body))
		if err != nil {
			t.Fatal(err)
		}
		defer r.Body.Close()
		if r.StatusCode != status {
			t.Fatalf("status %v", r.StatusCode)
		}
		b, err := io.ReadAll(r.Body)
		if err != nil {
			t.Fatal(err)
		}
		return string(b)
	}
	a, b := send(valid, 201), send(valid, 201)
	if len(a) != 24 || a == b || a[:12] != b[:12] {
		t.Fatal("bad grouping")
	}
	got, err := os.ReadFile(filepath.Join(c.dir, a+".txt"))
	if err != nil || string(got) != valid {
		t.Fatal("report content")
	}
	send(valid+"username=example", 400)
	send(strings.ReplaceAll(valid, "ned", "other-player"), 400)
	send(strings.Repeat("x", 1025), 413)
	if c.count != 2 {
		t.Fatal("invalid reports persisted")
	}
	c.count = 4096
	send(valid, 429)
}

func TestBirch070Reports(t *testing.T) {
	current := strings.NewReplacer("0.4.2.1", "0.5.0", "0.6.4.1", "0.7.0",
		"brook11-knockwater5", "brook15-knockwater6").Replace(valid)
	if !schema.MatchString(current) || schema.MatchString(strings.Replace(current, "0.5.0", "0.4.9", 1)) {
		t.Fatal("Brook 15 requires Dangerous Cavern 0.5.0")
	}
	valley := strings.NewReplacer("0.5.0", "0.5.1", "0.7.0", "0.7.1", "brook15", "brook16").Replace(current)
	if !schema.MatchString(valley) || schema.MatchString(strings.Replace(valley, "brook16", "brook15", 1)) {
		t.Fatal("DC 0.5.1 requires Brook 16")
	}
	unified := strings.NewReplacer("0.5.1", "0.22.0", "0.7.1", "0.8.0").Replace(valley)
	if !schema.MatchString(unified) || schema.MatchString(strings.Replace(unified, "0.8.0", "0.7.1", 1)) ||
		schema.MatchString(strings.Replace(unified, "brook16", "brook15", 1)) {
		t.Fatal("DC 0.22.0 requires Birch 0.8.0 and Brook 16")
	}
	for _, version := range []string{"0.4.9", "0.5.0"} {
		report := strings.NewReplacer("0.4.2.1", version, "0.6.4.1", "0.7.0",
			"brook11-knockwater5", "brook14-knockwater6").Replace(valid)
		if !schema.MatchString(report) || schema.MatchString(strings.Replace(report, "0.7.0", "0.6.8", 1)) {
			t.Fatalf("%s must identify Birch 0.7.0", version)
		}
	}
}
