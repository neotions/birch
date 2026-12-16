# BitTitan 0.9.0 · Cinder Harbor server

Use the 0.9.0 client and host together. The Harbor protocol now carries seven deployments, aerial NPCs, orbit state and private camera cues. Both guest and named sessions require matching builds. The server still accepts five players.

Extract the server ZIP on the Windows account used for setup. Open **Start-BitTitan.cmd** and choose the lighting for everyone before the server starts. Press **D** for day, **N** for night or **C** for a continuous 14-minute cycle. The launcher starts in daylight after 15 seconds without input.

For unattended launch, run `.\bittitan_accounts.exe server --time night` from this directory. Valid modes are `day` (default), `night` and `cycle`. Add `--headed --log --trace` for the same diagnostics as the launcher. The host broadcasts the mode and simulation tick to all clients, including late joins. Ctrl+C stops the host. Restarting resets the match and clock.

The public endpoint is **dangerous-cavern.squadserver.net:38121**. Forward **TCP 38121** to this PC and allow incoming connections to the extracted **bittitan_accounts.exe** on that port. Restrict incoming addresses to your players where practical. DC keeps TCP 38120. The native bittitan_host.exe listens only on loopback and starts automatically. Leave the Discord browser callback on local port 51234. Both games use the same public Discord app, so finish one sign-in before starting another on the same PC.

Run `.\bittitan_accounts.exe status 0.9.0` from the client directory to check the version, connection and occupancy. Local checks on the host bypass DNS. Check from another network to verify the router forward. To join, use **Multiplayer / Cinder Harbor → Join with Discord** in the game. LAN guest invites are a separate, local mode.

## Airspace checks

The source checkout includes a headless check named `bittitan_airspace_tests`. Build and run instructions are in `games/bittitan/README.md`. To check a running session, join with a matching client and press **F3**. Each public and private payload has an independent 4,096-byte limit. **F6** records the received sizes and local air counts to the client's traces. **F7** marks an event such as joining during an orbit. These client diagnostics are separate from server logs.

## Updates and backups

Keep `%APPDATA%\Birch\BitTitan\Server` private. Back it up before moving hosts. It contains the server identity and optional runtime diagnostics. The client pins this identity through bittitan-multiplayer.json. A replacement key requires new client settings. Keep DC's folder and settings separate.

Build the Windows Release target `bittitan` with Go installed. On first setup, run `.\bittitan_accounts.exe setup` in the canonical Release directory. This creates the private key and public JSON. Package with `scripts/package-bittitan-itch.ps1` from the checkout root. Update the client and operator packages together. Only publish the client.

Use `.\bittitan_accounts.exe monitor --once --plain` for a snapshot while tracing. The dashboard shows host ticks at 120 Hz and the simulation advances at 60 Hz. Profiles, DC campaign saves and Discord tokens are never included in the bundle.
