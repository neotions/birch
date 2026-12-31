# Dangerous Cavern 0.22.0 · Multiplayer

For a player release, confirm live compatibility before announcing multiplayer changes in the [itch.io patch notes](../../docs/PATCH_NOTES.md).

Use the matching 0.22.0 client, host and account helper. The private owner snapshot now includes the incoming damage direction and held item details. Disconnecting preserves personal claims during the same host session. Restarting the host resets them.

Update the client, account bridge, world packs and native host together. Deploy the matching Brook 16 and Knockwater 6 packs. Older builds need the matching client. Character progress is preserved. Back up the private server folder before changing versions. The account service reads DCP1 through DCP6 and writes DCP6 on the next save. It preserves both teleport timers, Strange Matter and the iron rail discoveries. Older multiplayer accounts earn Strange Matter on their next Hollow Hart victory. It records position and facing on disconnect, on travel and at five-second intervals while moving. Players with no saved location begin at the Hearth. A rollback to an older account service needs the original backup.

Crash diagnostics stay on the player's PC unless they explicitly send a report to a separately configured collector. The account server does not receive these diagnostics.

## Private operator item

The Magic Wand requires a verified Discord login and an explicit server-side grant. In the private profile directory create a single UTF-8 text file named `magic-wand.owner` containing the owner's 64-character lowercase profile filename stem, one space and the exact Discord username. Omit the rotating `.a` or `.b` suffix. Check both identifiers with the owner first. Keep the file out of client and server distributions. A missing file, a renamed account or a second account using the same character name grants nothing.

The service checks both identifiers on each new authenticated admission. Remove the file to revoke future grants and end an existing authorized session to revoke it immediately. The item is separate from saved gear. Equip it from the Bag and click once to blink to the missile's landing point. No clear foothold means no move. There is no secondary action.

## Player feedback

The Windows title screen accepts suggestions and bug reports through the configured account service on the existing pinned TLS connection. No extra port or Discord sign-in is required. The host can accept reports with five players connected.

Read the private inbox locally with PowerShell.

```powershell
$inbox = "$env:APPDATA\Birch\DangerousCavern\Server\feedback\inbox.jsonl"
if (Test-Path -LiteralPath $inbox) {
    Get-Content -LiteralPath $inbox -Tail 30 | ForEach-Object { $_ | ConvertFrom-Json } |
        Format-List utc,version,kind,text
}
```

A custom --profile-dir puts the same feedback folder beneath that directory. The first accepted message creates the file. Treat the free text as untrusted and private. Never upload it with the client. Each line contains only the receipt time in UTC, game version, category and message. The client confirms receipt after a successful disk sync. The server tracks source addresses in memory for rate limiting, with three submissions per address and 30 overall per minute. At 8 MiB or on an incomplete final line, the inbox stops accepting writes. Archive the file privately during maintenance and the next submission starts a new one.

Discord Rich Presence uses only the desktop app on the player's PC and remains independent of account login.

One shared Birch Brook and Knockwater Cave. **Five players total**, including the person hosting if they play. The itch ZIP includes the game and the Discord helper. The operator installs the matching native host separately.

## Open playtest releases

On each server update, build `dangerous_cavern` in the canonical Windows
Release tree. This also builds the native host and Go bridge. Run
`scripts/package-cavern-itch.ps1` to produce the
matching client ZIP. The script checks all three versions. Use Butler to publish the validated client directory to
`neotions/dangerous-cavern:windows` with the requested itch user version. See
`docs/DANGEROUS_CAVERNS_DEPLOYMENT.md` in the checkout for download verification and rollback.

For the server, stage the client contents and install the additional
`DangerousCavernHost` CMake component into that staging directory from
the same build. Keep the private server folder in AppData. Back up the
data and prior build, restart the server at its firewall-approved location,
then verify status from the extracted client. During open testing the
operator wants a restart with every update unless they mention active players.

## Upgrading from 0.4.1

Arrange a shared cutover. Stop the old server cleanly and back up its
private folder. Extract this version to a fresh folder. Use the same host
account and server key, and update every client together. Older profiles
keep their exact class and XP. After a profile has been saved in the new
format, restore from the backup if you need to roll back.

## Join the server

1. Extract the entire ZIP. Open `dangerous_cavern.exe` and select **Multiplayer**.
2. **Current server** shows the configured address, connection status and number online. It refreshes about every 12 seconds. A player reconnecting may still have a reserved slot. Starting in 0.4.6.3, a version mismatch disables Join and shows the client and server versions when available. Older clients can only report a connection failure. Update the complete client from itch.io.
3. Enter a character name and choose **Join with Discord**. Check the application on Discord's consent page and approve the identity request. Finish within two minutes and return to the game. Press **Esc** in the game to cancel.
4. Choose your class the first time. Returning players resume their saved location, with the nearest reachable checkpoint if a reset has closed the way. Walk a few steps apart to see each other's names. Stand together at the Tarn tracks before starting the Hart if you all want to participate.

You need no invitation, server code, port forwarding or Go installation to join. The host player follows the same steps. The game remembers the last accepted nickname locally. Names accept 1–16 letters A–Z, digits, hyphens, underscores and single spaces between words. Include at least one letter or number. Changing the name keeps the same Discord character.

## Start the server on the hosting PC

The shipped `multiplayer.json` selects **`dangerous-cavern.squadserver.net:38120`**. The public Discord application ID is `1581133885113114736`. The file also pins the host's public key. Only the original host's Windows account has the matching private key. The host player connects locally, so the router need not support NAT loopback.

### One-time checks

- In the [Discord Developer Portal](https://discord.com/developers/applications/1581133885113114736/oauth2) open **OAuth2 → Redirects**, add exactly `http://127.0.0.1:51234/callback` and save. The [authorization code exchange](https://docs.discord.com/developers/topics/oauth2) uses S256 PKCE and requests only `identify`. Keep port 51234 local to the browser's PC. Never forward it. Do not put an OAuth client secret or bot token into the game.
- In Cloudflare use an **A** record called `dangerous-cavern` under `squadserver.net`, pointing to the host's current public IPv4. Keep **DNS only** enabled. [Cloudflare's standard proxy](https://developers.cloudflare.com/fundamentals/reference/network-ports/) does not carry this TCP game service. The public address is discoverable. Update the record if your ISP changes it.
- Keep the existing **TCP 38120** router forward to the host's LAN IPv4. Reserve that LAN address in DHCP. The service handles sign-in, online count and gameplay on this port. Keep UDP, DMZ and router remote management off.
- Use a Windows Firewall rule for the extracted **`dangerous_cavern_accounts.exe`**. An old rule for `dangerous_cavern_host.exe` will not cover it. Limit incoming addresses to the public IPs of friends. Discord verifies identity. Anyone able to reach the service can otherwise try to join with a Discord account.

For a trusted home network using the Private firewall profile, open administrator PowerShell in the extracted folder. Replace the example addresses with the current public IPv4 of each friend's network. Adjust the list as needed. Check the network profile with `Get-NetConnectionProfile` first. The rule must match the active profile.

```powershell
$server = (Resolve-Path -LiteralPath '.\dangerous_cavern_accounts.exe').Path
$friends = @('198.51.100.22', '203.0.113.47')
New-NetFirewallRule -Name 'DC-Multiplayer-38120' -DisplayName 'Dangerous Cavern multiplayer' -Direction Inbound -Action Allow -Profile Private -Program $server -Protocol TCP -LocalPort 38120 -RemoteAddress $friends
```

Keep the firewall on and check for older broader rules. If you move the game or change addresses, remove the named rule before recreating it. See [Windows Firewall rule options](https://learn.microsoft.com/en-us/powershell/module/netsecurity/new-netfirewallrule).

### Each playtest

Finish any old session first. Only one process can use the game port. From **ordinary PowerShell** in the extracted folder, run

```powershell
.\dangerous_cavern_accounts.exe server
```

Wait for **Dangerous Cavern multiplayer ready**. Keep this window open. The service starts the native simulation privately. Players can come and go while it runs. Close the game clients and press **Ctrl+C** in the server terminal to finish. The server is independent of the host player's game window.

### Watch a dungeon run

| Option | What you get |
| --- | --- |
| `server` or `server --headless` | Normal dedicated host, minute heartbeat on stdout, no extra files or UI. |
| `server --headed` | Live terminal dashboard in this window. Ctrl+C stops the server and saves progress. |
| `--log` | Add the readable `runtime/server.log` for starts, stops, player count changes, travel, hunt changes and minute summaries. |
| `--trace` | Add `runtime/trace.jsonl` for a UTC snapshot every 120 simulation ticks, plus lifecycle events. |
| `monitor` | Follow the private trace from another terminal. Ctrl+C here closes just the view. |

Both file options work with either mode. Files live under the private profile directory. Each rotates at 8 MiB and keeps two backups. The records contain aggregate counts and timings. They omit player names, Discord IDs, addresses, tickets and save contents. An existing server needs the updated account service and native host together before it can emit the new records.

The dashboard shows five slots, tick time, the recent p99 trend, Brook and cave population, the hunt, Hollow Hart phase and five passages. Filled circles show open passages. A connection can occupy a slot before its character enters a world. Tick p95 and p99 cover the most recent 1,024 simulation ticks at most. The target is 8.333 ms at 120 Hz. Confirm p99 measures server command processing from queue entry through the receipt, excluding network round trips. Queue max is the highest observed wait in ticks since startup. Sim time counts processed ticks, so it can drift from wall time if the server falls behind.

The monitor runs in its own process and opens no network port. Each output has a separate 16-record queue. If a destination stalls, its samples can be dropped while the others continue. Check **Output drops** and **STALE** when investigating a gap. `--once` prints a single table. `--plain` disables terminal controls. Set `NO_COLOR=1` to keep live updates without color.

For a playtest, start one server with both files enabled. To keep the server running when you close the display, use two PowerShell windows.

```powershell
# Server window
.\dangerous_cavern_accounts.exe server --headless --log --trace

# Separate viewer
.\dangerous_cavern_accounts.exe monitor
```

For a single window, use `.\dangerous_cavern_accounts.exe server --headed --log --trace`. The default trace is at `%APPDATA%\Birch\DangerousCavern\Server\runtime\trace.jsonl`. Pass the same `--profile-dir` to both commands if you use a custom location.

To watch an older host without restarting, use `.\dangerous_cavern_accounts.exe monitor --follow .\server.log` with its redirected stdout file. This mode only has the old minute heartbeat. The time shown is the file modification time. You can also follow the new readable log with `--follow`.

## What survives a restart

- The host records **class, XP, purse, permanent weapons, potion discount and supper expiry** per verified Discord account as they change, including fractional XP. One character per account. Changing PCs or nicknames does not change the character. The check beside a name indicates the host verified a Discord login. The nickname is chosen by the player.
- A brief disconnect reserves your slot for about 15 seconds and lets the game resume. When you sign back in, you return to your saved position with your class equipment and unlocked weapons. Closed routes and locked fights send you to the nearest reachable checkpoint. Potions, personal chest claims, active encounters, shortcuts and the portal reset on server restart. Solo progress is separate.
- Keep a **private backup** of `%APPDATA%\Birch\DangerousCavern\Server` while the server is stopped. It contains `server.ed25519` and the per-account save files. To move hosting to another PC, transfer the complete private folder securely to that Windows account. Run only one host against these files. Never include this folder in a ZIP for friends or itch.
- Saves are indexed by a hash of the application and Discord account IDs. The server receives the Discord ID and discards OAuth tokens after verification. No Discord username, password, session token or raw Discord ID is written to a character save. The game sends other players the character name and verification status.

## Troubleshooting

- **Offline** — Check the host terminal first. From the extracted folder, run `.\dangerous_cavern_accounts.exe status`. If only the host can connect, check the DNS record, router forward, firewall program path, profile and allowed source addresses. From a friend's network, `Test-NetConnection dangerous-cavern.squadserver.net -Port 38120` checks TCP reachability only.
- **Discord does not finish** — Check the exact redirect, both clocks and outbound HTTPS access. Only one sign-in can listen on 51234 per PC at a time. Cancel a previous attempt before retrying.
- **Full or already connected** — Five characters can play at once. After an unexpected exit, allow the 15-second reconnect window to expire before signing in again.
- **Missing key or unreadable save** — Stop the server, check the correct Windows account and restore the private backup. Generating a new key changes the fingerprint trusted by every client.
- **End of demo** — Remove the router forward and use administrator PowerShell to remove only the rule above with `Remove-NetFirewallRule -Name 'DC-Multiplayer-38120'`. Back up the private folder before deleting any playtest data.
