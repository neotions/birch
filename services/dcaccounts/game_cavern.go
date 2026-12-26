//go:build !bittitan

package main

// Cavern uses its character store and never starts Bit Titan competitive rooms.
func openIdentities(string) (identityRegistry, error) { return nil, errProtocol }

const (
	gameTitle            = "Dangerous Cavern"
	gameFolder           = "DangerousCavern"
	gameExecutable       = "dangerous_cavern"
	publicSettings       = "multiplayer.json"
	defaultPort          = 38120
	defaultServerAddress = "dangerous-cavern.squadserver.net:38120"
	defaultDiscordID     = "1581133885113114736"
	persistentCharacters = true
)
