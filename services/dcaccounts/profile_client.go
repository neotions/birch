package main

import (
	"bufio"
	"context"
	"fmt"
	"os"
	"strings"
	"time"
)

// The game helper keeps session credentials out of game messages and argv.
func profileClient(ctx context.Context) {
	input := bufio.NewReaderSize(os.Stdin, maxLine)
	var avatar profileAvatar
	for {
		request, err := readLine(input)
		if err != nil {
			return
		}
		if request == "OWNER" {
			_, path, pathErr := serverPaths()
			cfg, loadErr := loadServerConfig(path)
			if pathErr == nil && loadErr == nil {
				fmt.Println(rememberedOwner(cfg.pin()))
			} else {
				fmt.Println("SIGNEDOUT")
			}
			continue
		}
		p, err := multiplayerEndpoint(ctx)
		if err != nil {
			fmt.Println("OFFLINE")
			continue
		}
		if request == "LOGIN" {
			// A user action can supersede a still-pending background refresh.
			// Restore locally remembered credentials before opening a browser.
			if len(loadSession(p.pin)) == 43 {
				if reply := p.profileCommand(ctx, "GET", &avatar); reply != "SIGNEDOUT" {
					fmt.Println(reply)
					continue
				}
			}
			record, e := p.requestCredentials(ctx, "profile", "", func(url string) error {
				_, err := fmt.Println("OPEN", url)
				return err
			}, func(prompt string) (string, error) {
				fmt.Println(prompt)
				response, err := readLine(input)
				name, ok := strings.CutPrefix(response, "NAME ")
				if !ok || err != nil {
					return "", errProtocol
				}
				return name, nil
			})
			if e != nil {
				fmt.Println("FAIL", e)
				continue
			}
			fmt.Println(p.profileExchange(ctx, "GET", &avatar, record))
			continue
		}
		fmt.Println(p.profileCommand(ctx, request, &avatar))
	}
}

// The verified numeric owner and optional image share one protected record.
func sessionFields(record string) (token, id, path string) {
	token, rest, _ := strings.Cut(record, " ")
	id, path, _ = strings.Cut(rest, " ")
	if !validDiscordID(id) {
		// Pre-0.22 records have no confirmed owner.
		return token, "", rest
	}
	return
}

func rememberedOwner(pin [32]byte) string {
	token, id, _ := sessionFields(loadSessionRecord(pin))
	if len(token) != 43 {
		return "SIGNEDOUT"
	}
	if id == "" {
		return "UNKNOWN"
	}
	return "OWNER " + (party{pin: pin}).localOwner(id)
}

// The optional image path lives inside the same protected record as its session.
// The avatar path stays local. A join sends the token and expected owner.
func profileSession(token string, r *bufio.Reader) string {
	line, err := readLine(r)
	if path, ok := strings.CutPrefix(line, "AVATAR "); err == nil && ok && avatarPathPattern.MatchString(path) {
		return token + " " + path
	}
	return token
}

func loadSession(pin [32]byte) string {
	token, _, _ := strings.Cut(loadSessionRecord(pin), " ")
	return token
}

// Local presets and queued awards belong to one installation and account.
// The server still receives its original numeric ID and checks it against the session.
func (p party) localOwner(id string) string {
	return rawURL.EncodeToString(p.pin[:]) + "." + id
}

func (p party) profileRequest(request string) (string, bool) {
	rest, tagged := strings.CutPrefix(request, "ACCOUNT ")
	if !tagged {
		return request, true
	}
	owner, action, ok := strings.Cut(rest, " ")
	id, same := strings.CutPrefix(owner, p.localOwner(""))
	if !ok || !same || id == "" {
		return "", false
	}
	return "ACCOUNT " + id + " " + action, true
}

func (p party) profileCommand(ctx context.Context, request string, avatar *profileAvatar) string {
	return p.profileExchange(ctx, request, avatar, "")
}

// A login credential stays in memory until the initial authenticated GET
// confirms its owner. Canceling the helper mid-request cannot silently save it.
func (p party) profileExchange(ctx context.Context, request string, avatar *profileAvatar, candidate string) string {
	request, same := p.profileRequest(request)
	if !same {
		return "CHANGED"
	}
	stored := loadSessionRecord(p.pin)
	record := stored
	if candidate != "" {
		if old, _, _ := sessionFields(stored); len(old) == 43 {
			return "CHANGED"
		}
		record = candidate
	}
	token, owner, path := sessionFields(record)
	if len(token) != 43 {
		*avatar = profileAvatar{}
		return "SIGNEDOUT"
	}
	conn, err := p.dial(ctx)
	if err != nil {
		return "OFFLINE"
	}
	defer conn.Close()
	stop := context.AfterFunc(ctx, func() { conn.Close() })
	defer stop()
	conn.SetDeadline(time.Now().Add(5 * time.Second))
	if _, err = fmt.Fprintln(conn, "USER PROFILE", token, request); err != nil {
		return "OFFLINE"
	}
	reply, err := readLine(bufio.NewReaderSize(conn, maxLine))
	if err != nil {
		return "OFFLINE"
	}
	if loadSessionRecord(p.pin) != stored {
		*avatar = profileAvatar{}
		return "CHANGED"
	}
	if reply == "ACCOUNT_UNAVAILABLE" {
		return "FAIL Cannot reach the account service. Try again."
	}
	if reply == "SIGNEDOUT" {
		*avatar = profileAvatar{}
		if candidate == "" && loadSession(p.pin) == token {
			saveSession(p.pin, "")
		}
	}
	if state, ok := strings.CutPrefix(reply, "STATE "); ok {
		id, _, _ := strings.Cut(state, " ")
		if owner != "" && owner != id {
			return "CHANGED"
		}
		if candidate != "" {
			if ctx.Err() != nil || owner == "" || strings.Count(state, "|") != 5 {
				return "OFFLINE"
			}
			if saveSession(p.pin, candidate) != nil {
				return "FAIL Cannot remember this session."
			}
		}
		return avatar.attach(ctx, p.localOwner(id), path, "STATE "+p.localOwner(state))
	}
	return reply
}
