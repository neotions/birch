package gateway

import (
	"birch.local/dcaccounts/internal/matchmaking"
	"strings"
)

type Destination uint8

const (
	Reject Destination = iota
	User
	Feedback
	Health
	Game
)

// Decode the public Bit Titans control line before looking up any native
// instance. Old status probes still select the primary rotation.
func Decode(line string) (Destination, matchmaking.Room, string) {
	op, request, _ := strings.Cut(line, " ")
	switch op {
	case "USER":
		return User, 0, request
	case "GATEWAY":
		if line == "GATEWAY STATUS" {
			return Health, 0, ""
		}
	case "FEEDBACK":
		return Feedback, 0, line
	case "STATUS":
		if line == "STATUS" {
			return Game, matchmaking.Domination, line
		}
	case "ASSAULT":
		return Game, matchmaking.Assault, request
	case "DOM":
		return Game, matchmaking.Domination, request
	case "EDEN":
		return Game, matchmaking.Featured, request
	}
	return Reject, 0, ""
}
