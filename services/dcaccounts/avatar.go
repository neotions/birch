package main

import (
	"bytes"
	"context"
	"encoding/hex"
	"fmt"
	"image/png"
	"io"
	"net/http"
	"regexp"
	"strconv"
	"time"
)

// Only an existing Discord image route can enter the protected session record.
var avatarPathPattern = regexp.MustCompile(`^(avatars/[1-9][0-9]{0,19}/(a_)?[0-9a-f]{32}|embed/avatars/[0-5])\.png$`)

func (u discordUser) avatarPath() string {
	if !validDiscordID(u.ID) {
		return ""
	}
	if u.Avatar != "" {
		path := "avatars/" + u.ID + "/" + u.Avatar + ".png"
		if avatarPathPattern.MatchString(path) {
			return path
		}
		return ""
	}
	id, _ := strconv.ParseUint(u.ID, 10, 64)
	index := (id >> 22) % 6
	if tag, err := strconv.ParseUint(u.Discriminator, 10, 16); err == nil && tag != 0 {
		index = tag % 5
	}
	return fmt.Sprintf("embed/avatars/%d.png", index)
}

// Only this helper's main loop reads the preview. Replacing the channel on
// account change ensures a delayed response cannot appear on another pilot.
type profileAvatar struct {
	owner, path string
	ready       <-chan string
}

func (a *profileAvatar) attach(ctx context.Context, owner, path, state string) string {
	if a.owner != owner || a.path != path {
		*a = profileAvatar{owner: owner, path: path}
		if avatarPathPattern.MatchString(path) {
			ready := make(chan string, 1)
			a.ready = ready
			go func() { ready <- avatarPixels(ctx, discordHTTPS, path) }()
		}
	}
	select {
	case pixels := <-a.ready:
		a.ready = nil
		// The local profile pipe allows 4096 bytes. Account data takes priority.
		if pixels != "" && len(state)+len(" AVATAR ")+len(pixels) <= 4096 {
			return state + " AVATAR " + pixels
		}
	default:
	}
	return state
}

func avatarPixels(ctx context.Context, transport http.RoundTripper, path string) string {
	if !avatarPathPattern.MatchString(path) {
		return ""
	}
	client := http.Client{
		Transport:     transport,
		Timeout:       3 * time.Second,
		CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse },
	}
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, "https://cdn.discordapp.com/"+path+"?size=64", nil)
	if err != nil {
		return ""
	}
	resp, err := client.Do(req)
	if err != nil {
		return ""
	}
	defer resp.Body.Close()
	const limit = 256 << 10
	if resp.StatusCode != http.StatusOK || resp.ContentLength > limit {
		return ""
	}
	data, err := io.ReadAll(io.LimitReader(resp.Body, limit+1))
	if err != nil || len(data) > limit {
		return ""
	}
	// Default avatars can ignore the requested size. Check before allocating.
	cfg, err := png.DecodeConfig(bytes.NewReader(data))
	const side = 24
	if err != nil || cfg.Width != cfg.Height || cfg.Width < side || cfg.Width > 512 {
		return ""
	}
	img, err := png.Decode(bytes.NewReader(data))
	if err != nil {
		return ""
	}
	// Average each cell in premultiplied RGB, compositing transparency on dark.
	rgb := make([]byte, 0, 3*side*side)
	for y := range side {
		for x := range side {
			var red, green, blue, count uint32
			for j := y * cfg.Height / side; j < (y+1)*cfg.Height/side; j++ {
				for i := x * cfg.Width / side; i < (x+1)*cfg.Width/side; i++ {
					r, g, b, a := img.At(i, j).RGBA()
					bg := (65535 - a) / 16
					red += r + bg
					green += g + bg
					blue += b + bg
					count++
				}
			}
			rgb = append(rgb, byte(red/count>>8), byte(green/count>>8), byte(blue/count>>8))
		}
	}
	return hex.EncodeToString(rgb)
}
