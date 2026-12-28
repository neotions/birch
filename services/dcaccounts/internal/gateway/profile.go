// Package gateway decodes requests at the TLS boundary. It cannot open the
// database or admit players to a native room.
package gateway

import (
	"context"
	"errors"
	"fmt"
	"strconv"
	"strings"

	"birch.local/dcaccounts/internal/accounts"
)

func NameError(err error) string {
	switch {
	case errors.Is(err, accounts.ErrInvalidName):
		return "NAME_INVALID"
	case errors.Is(err, accounts.ErrNameTaken):
		return "NAME_TAKEN"
	default:
		return "ACCOUNT_UNAVAILABLE"
	}
}

// Profile accepts a user service session only. A room ticket or tunnel grant
// confers no access. Tagged mutations protect against a stale local account.
func Profile(ctx context.Context, s *accounts.Service, token, request string) string {
	id, name, err := s.Session(token)
	if errors.Is(err, accounts.ErrSignedOut) {
		return "SIGNEDOUT"
	}
	if err != nil {
		return "ACCOUNT_UNAVAILABLE"
	}
	rest, tagged := strings.CutPrefix(request, "ACCOUNT ")
	if tagged {
		owner, action, found := strings.Cut(rest, " ")
		if !found || owner != id {
			return "CHANGED"
		}
		request = action
	}
	var c accounts.Career
	switch {
	case request == "LOGOUT":
		if s.Logout(token) != nil {
			return "ERROR"
		}
		return "SIGNEDOUT"
	case request == "GET":
		c, err = s.ReadCareer(id)
	case tagged && strings.HasPrefix(request, "RENAME "):
		name = strings.TrimPrefix(request, "RENAME ")
		if err = s.Rename(ctx, id, name); err != nil {
			return NameError(err)
		}
		c, err = s.ReadCareer(id)
	case strings.HasPrefix(request, "SAVE "):
		parts := strings.SplitN(request, " ", 5)
		if len(parts) != 5 {
			return "ERROR"
		}
		index, e := strconv.Atoi(parts[1])
		rev, f := strconv.Atoi(parts[2])
		kit, g := strconv.Atoi(parts[3])
		if e != nil || f != nil || g != nil {
			return "ERROR"
		}
		c, err = s.SaveClass(id, index, accounts.Class{Name: parts[4], Kit: kit, Revision: rev})
	case strings.HasPrefix(request, "AI "):
		// Old outboxes can retire entries. No public command creates a round.
		return "EXPIRED"
	default:
		return "ERROR"
	}
	if err != nil {
		return "ERROR"
	}
	var out strings.Builder
	// Keep legacy used XP in place so the 15 weapon values and 5 classes
	// continue to align with the existing native decoder.
	fmt.Fprint(&out, "STATE ", id, " ", name, " ", c.XP/4, " ", c.Used/4)
	for _, xp := range c.Guns {
		fmt.Fprintf(&out, " %d", xp/4)
	}
	for _, slot := range c.Slots {
		fmt.Fprintf(&out, " %d %d %s|", slot.Revision, slot.Kit, slot.Name)
	}
	return out.String()
}
