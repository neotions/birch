package main

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestRealmUsesVerifiedNameOnly(t *testing.T) {
	s := newTestProfiles(t)
	for _, test := range []struct {
		id, name, provider string
		allowed            bool
	}{
		{discordTestUser, "Explorer", "neotions", true},
		{discordTestUser, "neotions", "Explorer", false},
		{discordTestUser, "neotions", "", false},
		{"0", "neotions", "neotions", false},
	} {
		var requests strings.Builder
		c := newCampaign(&requests, s)
		c.replies <- "TICKET 123abc"
		_, err := c.issueVerified(test.id, test.name, test.provider)
		if err != nil || strings.HasPrefix(requests.String(), "REALM ") != test.allowed {
			t.Fatalf("wrong realm decision for %+v: %v", test, err)
		}
	}
}

func TestWandRequiresPinnedAccountAndProviderIdentity(t *testing.T) {
	s := newTestProfiles(t)
	key, err := s.key(discordTestUser)
	if err != nil {
		t.Fatal(err)
	}
	const user = "owner"
	if s.wandOwner(discordTestUser, user) {
		t.Fatal("missing configuration granted wand")
	}
	if err = os.MkdirAll(s.dir, 0700); err != nil {
		t.Fatal(err)
	}
	if err = os.WriteFile(filepath.Join(s.dir, "magic-wand.owner"), []byte(fmt.Sprintf("%x %s\n", key, user)), 0600); err != nil {
		t.Fatal(err)
	}
	for _, test := range []struct {
		id, name, provider string
		granted            bool
	}{
		{discordTestUser, "Explorer", user, true},
		{discordTestUser, user, "", false},
		{discordTestUser, user, "renamed", false},
		{"123456789012345678", user, user, false},
		{"0", user, user, false},
	} {
		var requests strings.Builder
		c := newCampaign(&requests, s)
		c.replies <- "TICKET 123abc"
		ticket, err := c.issueVerified(test.id, test.name, test.provider)
		if err != nil || ticket != "123abc" || strings.HasPrefix(requests.String(), "WAND ") != test.granted {
			t.Fatalf("unexpected private admission for %+v: %v", test, err)
		}
	}
}
