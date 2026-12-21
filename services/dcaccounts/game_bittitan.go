//go:build bittitan

package main

// Both builds live in the same Release directory. Never read Cavern's
// server identity, launch its native host or load its campaign profiles.
const (
	gameTitle            = "Bit Titans"
	gameFolder           = "BitTitan"
	gameExecutable       = "bittitan"
	publicSettings       = "bittitan-multiplayer.json"
	defaultPort          = 38121
	defaultServerAddress = "dangerous-cavern.squadserver.net:38121"
	defaultDiscordID     = "1583534967881736416"
	persistentCharacters = false
)
