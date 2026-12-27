package main

import (
	"bufio"
	"bytes"
	"image"
	"image/color"
	"image/draw"
	"image/png"
	"net/http"
	"strings"
	"testing"
)

func TestProfileAvatarPaths(t *testing.T) {
	for _, tc := range []struct {
		user discordUser
		want string
	}{
		{discordUser{ID: "4194304", Discriminator: "0"}, "embed/avatars/1.png"},
		{discordUser{ID: "4194304", Discriminator: "0012"}, "embed/avatars/2.png"},
		{discordUser{ID: "4194304", Avatar: "abc/../bad"}, ""},
		{discordUser{ID: "4194304", Avatar: "0123456789abcdef0123456789abcdef"}, "avatars/4194304/0123456789abcdef0123456789abcdef.png"},
	} {
		if got := tc.user.avatarPath(); got != tc.want {
			t.Errorf("got %q, want %q", got, tc.want)
		}
	}
	for _, line := range []string{"", "AVATAR https://example.org/x.png\n", "AVATAR embed/avatars/6.png\n", "AVATAR embed/avatars/0.png?other\n"} {
		if profileSession("token", bufio.NewReader(strings.NewReader(line))) != "token" {
			t.Fatal("invalid or absent avatar changed the session")
		}
	}
}

func TestProfileAvatarThumbnail(t *testing.T) {
	const path = "embed/avatars/1.png"
	encode := func(w, h int) string {
		img := image.NewRGBA(image.Rect(0, 0, w, h))
		draw.Draw(img, img.Bounds(), image.NewUniform(color.RGBA{R: 50, G: 128, B: 255, A: 255}), image.Point{}, draw.Src)
		var data bytes.Buffer
		if err := png.Encode(&data, img); err != nil {
			t.Fatal(err)
		}
		return data.String()
	}
	body := encode(64, 64)
	transport := discordRoundTrip(func(r *http.Request) (*http.Response, error) {
		if r.URL.String() != "https://cdn.discordapp.com/"+path+"?size=64" || r.Header.Get("Authorization") != "" {
			t.Fatal("unexpected CDN request or credentials")
		}
		return discordReply(200, body), nil
	})
	if got := avatarPixels(t.Context(), transport, path); got != strings.Repeat("3280ff", 24*24) {
		t.Fatal("wrong thumbnail dimensions or channels")
	}
	for _, body = range []string{"invalid", encode(513, 513), encode(32, 64), body + strings.Repeat("x", 256<<10)} {
		if avatarPixels(t.Context(), transport, path) != "" {
			t.Fatal("unbounded or malformed image accepted")
		}
	}
}

func TestDiscardOldProfileAvatar(t *testing.T) {
	ready := make(chan string, 1)
	ready <- "old"
	avatar := profileAvatar{owner: "previous", path: "embed/avatars/2.png", ready: ready}
	if got := avatar.attach(t.Context(), "next", "", "STATE next"); got != "STATE next" || avatar.ready != nil {
		t.Fatal("thumbnail crossed account boundary")
	}
}
