# Dangerous Cavern Windows deployment

Publish Dangerous Cavern through Butler on the existing [Dangerous Cavern project](https://neotions.itch.io/dangerous-cavern). Use **neotions/dangerous-cavern:windows** for the client. The Windows app updates from that channel. The native host and private data stay on the server PC. Screenshots belong in the itch page editor and are a separate deliverable.

## From Ice to Sea on December 16, 2026

[Windows build 2733149](../artifacts/dc051/itch-deploy/status.log) replaced 2701248 on upload 21326099. Dangerous Cavern 0.5.1 runs on Birch 0.7.1 with Brook 16 and Knockwater 6. The patch was 18.20 MiB. The [client ZIP](../artifacts/itch/Dangerous-Cavern-0.5.1-windows-x64.zip) has SHA-256 `8656fe337331cfb62462562a5786c7d455037eba1786601a30d55072783b6c0d`.

- [The downloaded client](../artifacts/dc051/itch-deploy/verification.log) matched all 79 public files by path and SHA-256. It rendered the arrival, Gullrock approach, Snowcap, Dungeon Test at the Upfall, the Strange Dimension, both loading cards, version warning and title.
- All 195 game tests passed before the hitbox update. The revised build passed 62 distinct focused game tests and 58 network tests. The account service ran the separate packaged save and restart fixture. The Windows symlink subtest was skipped. The 25% increase applies to enemy damage regions for player attacks. Armor, player hitboxes and movement are unchanged.
- Verified the 75-file [previous installation](../artifacts/dc051/itch-deploy/previous-install/) and all 12 original private files before the switch. The private rollback copy is a ZIP protected with Windows DPAPI for the current user, stored in the ignored local profile outside the upload directory. All 81 files at the firewall-approved installation matched the server stage. Both server executables reported 0.5.1.
- The staged host passed [two loopback starts](../artifacts/dc051/itch-deploy/loopback-restart/result.log) with an isolated test profile. The downloaded helper reported ONLINE at 0/5 on both starts. The previous 0.4.8.1 helper reported MISMATCH with 0.5.1.
- The host was offline before deployment. Startup from the build session failed at the private account directory lock. The [downloaded helper](../artifacts/dc051/itch-deploy/host-status.log) reported OFFLINE. Run [Start-DC-Server.cmd](../artifacts/dc051/itch-deploy/Start-DC-Server.cmd) from the original Windows account to verify a private sibling backup and start the dashboard. Check for ONLINE with the downloaded helper before announcing availability.

## 0.4.8.1 server monitor update on December 13, 2026

[Butler build 2701248](../artifacts/dc0481/runtime-deploy/status.log) replaced 2700842 on Windows upload 21326099. The 6.47 MiB patch updates the account helper. The game and protocol stay at 0.4.8.1 with Birch 0.6.8. The [runtime client ZIP](../artifacts/itch/Dangerous-Cavern-0.4.8.1-windows-x64-runtime.zip) has SHA-256 `768213717944480994451a33f2be55fafb5a1ca54c13dd8f60e352849c9198cc`.

- Butler validation and dry run passed. [All 73 files in the fresh download matched](../artifacts/dc0481/runtime-deploy/verification.log) the public package by path and hash. The downloaded game captured the arrival and the downloaded helper reported ONLINE with 0/5 players. A remote Discord join remains untested.
- The old host was idle at the switch. Verified the [previous installation](../artifacts/dc0481/runtime-deploy/previous-install/) and the private sibling backup `Server-pre-runtime-20261213-144034` before replacing the two server executables and guide. The installed files matched the private stage.
- Started the Windows server with `server --headed --log --trace`. Leave the server terminal open while playing. Ctrl+C there saves and stops the server. [Watch-Server.cmd](../artifacts/dc0481/Watch-Server.cmd) opens a second, read-only monitor. See the [operator guide](../games/dangerous_cavern/HOSTING.md#watch-a-dungeon-run) for the headless option, trace location and retention.

## Initial 0.4.8.1 Windows release on December 13, 2026

**Published as [Butler build 2700842](../artifacts/dc0481/distribution/status.log)** on Windows upload 21326099, replacing build 2695266. The 5.63 MiB patch reused 93.44% of the previous data. The downloaded game reports Dangerous Cavern 0.4.8.1 and Birch 0.6.8.

- [Test checklist](DANGEROUS_CAVERN_0_4_8_CHECKLIST.md) and [local build evidence](../artifacts/dc0481/distribution/). All 73 extracted files matched the staged public client. The 75-file private stage adds the dedicated host and its operator guide. The installation rollback copy matched the live installation.
- [Windows archive](../artifacts/itch/Dangerous-Cavern-0.4.8.1-windows-x64.zip) SHA-256 `caac90278a0feaff321876c9d052b0a2981298b4767b1429a8da639ccccfd037`. Butler validation and the dry run passed. The extracted helper correctly reported a version mismatch against the 0.4.8 host.
- A fresh channel download matched all 73 public files by path and SHA-256. The downloaded game rendered the arrival, strongbox, deletion confirmation, Nell's offer, warm iron, both loading screens, version warning, title and bag.
- The operator authorized publication after the initial occupancy hold. The sole connection at shutdown was the local itch helper. Verified separate backups of 75 installation files and seven private files. The upgraded installation matched the 75 staged files. The account bridge and host reported 0.4.8.1. The downloaded helper reported ONLINE at 0/5 and the old helper reported MISMATCH with 0.4.8.1.

## Between Two Flecks on December 13, 2026

The prior Windows release was [Dangerous Cavern 0.4.8 and Birch 0.6.8](DANGEROUS_CAVERN_0_4_8.md). **Butler build 2695266** completed on upload 21326099, channel `neotions/dangerous-cavern:windows`. The previous build was 2693993. The 9.64 MiB patch reused 90.01% of the previous data.

- The client archive `Dangerous-Cavern-0.4.8-windows-x64.zip` has SHA-256 `5d158d076fc48957563a62d9ee6e9b47abde369d1ba9f4fef993f06b6720d27a`. Butler validated the native Play action and the Visual C++ prerequisite. All 73 files in the ZIP and in a fresh channel download matched the staged client by SHA-256.
- The fetched executable reported 0.4.8 and Birch 0.6.8, loaded the Upfall, and rendered both loading screens, the mismatch screen, title, class selection and Bag. The public package contains the Discord helper. The host and private server files stayed off itch.
- The host reported 0/5 before publication and again immediately before shutdown. Verified 75 previous installation files and seven private files against separate rollback copies. Verified the 75-file replacement against the private stage in the existing firewall-approved location. Both the native host and the account service reported 0.4.8.
- After the switch, the downloaded helper reported ONLINE at 0/5. The previous helper reported MISMATCH with 0.4.8. No external player or Discord authorization was used for these status checks.
- DCP6 adds the travel deadlines and records the new unlocks. Keep the previous private save backup with the previous installation for recovery. Old multiplayer accounts obtain Strange Matter from their next Hart victory.

## Knockwater login fix on December 13, 2026

Windows build **2693993** on upload 21326099 replaced build 2693907 and kept version **0.4.7**. Only `dangerous_cavern.exe` changed. Butler published a 3.99 MiB patch. The live Windows host and account service stayed online throughout.

The title menu now admits verified characters returning directly to Knockwater. The Windows tests cover a new character, a return to the Brook, a reachable cave save and a cave save behind reset crossings. The latter checks the actual arrival and reopens the profile after a graceful server stop. The bootstrap test runs its guest host in a private temporary directory so it can run alongside the live service.

- Local archive `Dangerous-Cavern-0.4.7-windows-x64-lobby.zip` has SHA-256 `16465451a09f7c162e54944f91aed42a96b29551fe89c7191fc45ce1c5bc8034`.
- All 15 targeted CTest cases, Go vet and both Go suites passed. All 73 files fetched from itch matched the staged hashes. The fetched build rendered the game and menu checks and its status helper reported the server online.
- For another build at the same protocol version, compare Butler build IDs and the downloaded file hashes. The version string alone cannot identify this fix.

## Initial 0.4.7 release on December 13, 2026

| Check | Result |
| --- | --- |
| Project and upload | Project 5583593, Windows upload 21326099 |
| Previous build | 2690827, version 0.4.6.3 |
| Published build | **2693907**, version **0.4.7** |
| Runtime versions | Dangerous Cavern 0.4.7, Birch 0.6.7, host and account service 0.4.7, Brook 14 and Knockwater 6 |
| Local archive | `Dangerous-Cavern-0.4.7-windows-x64.zip` |
| Local ZIP SHA-256 | `2eb7b7ff54754e54b683911888fdd18117c32654f2a90597eddadfdf7311ac07` |
| Butler | Published a 10.11 MiB patch. Butler reused 89.36% of the previous build. The completed channel entry showed 0.4.7. |
| Verification | All 73 files fetched from itch matched by relative path and SHA-256. The downloaded client rendered the Mana Bomb at the Fishery, the title, both loading cards and the version warning. |
| Server | Checked 0/5 before the stop. Verified the 75-file previous installation and the five private files against separate backups. Switched the approved installation to the verified 75-file private stage. The fetched helper returned ONLINE with 0/5. The old helper returned MISMATCH with 0.4.7. |
| Linux | Private x86-64 Ubuntu candidate tested separately. Keep the live game on Windows. |

The release evidence is local under `artifacts/dc047`. The final Windows stage, previous installation, Butler receipt and download are in `distribution`. The private profile backup is a sibling of the live data directory with the same timestamp as the installation backup. Keep these directories private.

## Previous release on December 12, 2026

| Check | Result |
| --- | --- |
| Project and upload | Project 5583593, Windows upload 21326099 |
| Previous build | 2690589, version 0.4.6.2 |
| Published build | **2690827**, version **0.4.6.3** |
| Runtime versions | Dangerous Cavern 0.4.6.3, Birch 0.6.6, host and account service 0.4.6.3, Brook 14 and Knockwater 6 |
| Local archive | `Dangerous-Cavern-0.4.6.3-windows-x64.zip` |
| Local ZIP SHA-256 | `fe5155ec48f1dfdb508aec570376b6c369aa0c003d5e59136fadd1b6ee5f088e` |
| Butler 15.32.0 | 9.62 MiB patch. The channel reported the completed build with the requested label. |
| Download verification | A fresh Butler fetch matched all 73 public files by relative path and SHA-256. The fetched executable rendered both destination cards, version warning, title menu and Birch Brook opening with Vulkan. |
| Multiplayer | Backed up the idle host and private saves, updated both executables and world packs, then verified the downloaded helper reported ONLINE with 0 of 5 players. |

The itch version, game executable, account helper, dedicated host and ZIP all use the numeric version. Keep the Windows and Linux packages separate. Only publish the Windows client directory on the Windows channel.

The [operator guide](../games/dangerous_cavern/HOSTING.md) covers the new private feedback inbox. Keep that folder with the private server backup. The 0.4.6.1 packaged client helper was checked against an isolated loopback server for both report categories and offline handling. The Discord desktop protocol was tested with a simulated peer. Neither test posts a real message or changes a live user's presence.

## Build and test

Draft [player patch notes](PATCH_NOTES.md) against the last completed itch.io build before preparing the release candidate.

Run PowerShell from the root of the existing Windows checkout. Use the signed-in Butler installation. The API token stays in Butler's identity store. The public client needs only the approved address, Discord application ID and public key fingerprint in `multiplayer.json`.

```powershell
$ErrorActionPreference = 'Stop'
$butler = 'C:\Tools\butler\butler.exe'
$cmake = '.tools/python/cmake/data/bin/cmake.exe'
$build = 'build/windows-release'
$release = "$build/Release"
$version = '0.5.1'
$label = $version
$target = 'neotions/dangerous-cavern:windows'
$client = "$PWD/artifacts/itch/Dangerous-Cavern-$version-windows-x64"
$work = "$PWD/artifacts/dc-$version-$(Get-Date -Format yyyyMMdd-HHmmss)"
New-Item -ItemType Directory -Path $work | Out-Null

& $butler status neotions/dangerous-cavern --show-all-files
& $cmake --preset windows-release -DBIRCH_SCOPE=dc
& $cmake --build $build --config Release --target dangerous_cavern dangerous_cavern_host dangerous_cavern_tests cavern_campaign_network_tests --parallel 6 -- /nr:false
if ($LASTEXITCODE) { throw 'Release build failed' }
foreach ($name in 'dangerous_cavern_tests','cavern_campaign_network_tests') {
    & "$release/$name.exe"
    if ($LASTEXITCODE) { throw "$name failed" }
}
$env:DC_TEST_GAME = (Resolve-Path "$release/dangerous_cavern.exe").Path
$env:DC_TEST_NATIVE_HOST = (Resolve-Path "$release/dangerous_cavern_host.exe").Path
$env:DC_TEST_NATIVE_CLIENT = (Resolve-Path "$release/cavern_campaign_network_tests.exe").Path
foreach ($service in 'dcaccounts','dcreports') {
    Push-Location "services/$service"
    try {
        go test -count=1 -ldflags="-X main.gameVersion=$version" ./...
        if ($LASTEXITCODE) { throw "$service tests failed" }
    } finally { Pop-Location }
}
```

Run the [development checks](DEVELOPMENT.md) for the changed engine features. Review the existing channel and version before uploading. If the host reports players online, coordinate downtime. Each restart ends the current hunt and session inventory.

## Prepare the two installations

```powershell
& scripts/package-cavern-itch.ps1 -Version $version
if ($LASTEXITCODE) { throw 'Client packaging failed' }
& $butler validate $client
if ($LASTEXITCODE) { throw 'Manifest or prerequisite validation failed' }
& $butler push $client $target --userversion $label --dry-run
if ($LASTEXITCODE) { throw 'Dry run failed' }
[IO.Compression.ZipFile]::ExtractToDirectory("$client.zip", "$work/extracted")
& "$work/extracted/dangerous_cavern.exe" --audio-off --frames 70 --cavern-preview arrival-hill --capture "$work/extracted.bmp"
if ($LASTEXITCODE) { throw 'Extracted client failed' }

$stage = "$work/stage"
Copy-Item -LiteralPath $client -Destination $stage -Recurse
& $cmake --install $build --config Release --component DangerousCavernHost --prefix $stage
if ($LASTEXITCODE) { throw 'Private host staging failed' }
& "$stage/dangerous_cavern_host.exe" --version
& "$stage/dangerous_cavern_accounts.exe" --version
& "$work/extracted/dangerous_cavern_accounts.exe" status
```

The packaging script checks versions and rejects an existing output. Keep the previous archive and checksum. Use a fresh output name for a deliberate restage. Check the dry run for the native Play action, Discord helper, public config, two world packs and required assets. Exclude the native host, private reports service, operator guide, keys, profile databases, diagnostics, raw captures and backups. **Push only the client directory.** The private stage and the parent artifacts folder contain other material.

## Publish and verify

```powershell
& $butler push $client $target --userversion $label
if ($LASTEXITCODE) { throw 'Butler push failed' }
& $butler status $target
```

An upload can finish while itch is still processing the patch. Repeat the status command until the completed row shows the expected build and user version. Record the build ID. A pending row is insufficient. Fetch to a fresh directory and verify the actual channel contents.

```powershell
$download = "$work/itch-fetched"
& $butler fetch $target $download
if ($LASTEXITCODE) { throw 'Fetch failed' }
function Get-CavernFileList($root) {
    foreach ($file in Get-ChildItem -File -Force -Recurse -LiteralPath $root) {
        [IO.Path]::GetRelativePath($root, $file.FullName) + ' ' + (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
    }
}
if (Compare-Object @(Get-CavernFileList $client) @(Get-CavernFileList $download)) {
    throw 'Downloaded files differ from validated client'
}
& "$download/dangerous_cavern.exe" --version
& "$download/dangerous_cavern.exe" --audio-off --frames 80 --cavern-preview arrival-hill --capture "$work/published.bmp"
if ($LASTEXITCODE) { throw 'Downloaded client failed' }
foreach ($card in 'loading-brook','loading','mismatch','title') {
    & "$download/dangerous_cavern.exe" --audio-off --capture-menu $card --capture "$work/$card.bmp"
    if ($LASTEXITCODE) { throw 'Loading capture failed' }
}
```

After verifying the matching client and any required server changes, [publish and verify the itch.io devlog](PATCH_NOTES.md#when-publishing). Record its URL and completed build ID.

## Switch the demo server

1. Check the current service path with `Get-Process dangerous_cavern_accounts,dangerous_cavern_host | Select-Object Id,Path`. The firewall-approved installation on this PC still uses the directory name `artifacts/itch/Dangerous-Cavern-0.4.1-windows-x64-multiplayer`. Check executable versions independently. Preserve that path and compare its public configuration with the stage.
2. Copy the old installation into a separate rollback folder. Recheck player count immediately before stopping the account service. For a foreground server use Ctrl+C. For a hidden idle server, stop only the identified account process and wait for its native child to exit. The account pipe closing ends the simulation.
3. With both stopped, back up the complete `%APPDATA%\Birch\DangerousCavern\Server` directory to a timestamped private sibling. Verify the backup, including the signing key and account files. Keep these outside all upload folders. Include the private `magic-wand.owner` file if present. This optional authorization is local to the operator. It must stay outside the client ZIP and Linux distribution.
4. Copy the contents of the private stage into the verified installation, including both world packs. Check hashes against the stage. Start the account service once. It launches its own native child.

```powershell
$live = (Resolve-Path 'artifacts/itch/Dangerous-Cavern-0.4.1-windows-x64-multiplayer').Path
Start-Process -FilePath "$live/dangerous_cavern_accounts.exe" -ArgumentList 'server' -WorkingDirectory $live -WindowStyle Hidden -RedirectStandardOutput "$work/server.log" -RedirectStandardError "$work/server-errors.log"
```

Wait for the multiplayer ready message. Check that the two processes remain running, then run `& "$download/dangerous_cavern_accounts.exe" status $version`. An ONLINE result checks the client helper, server version and advertised player count. The unversioned status command checks reachability and occupancy only. A separate Discord sign-in and remote join are needed to verify a friend's connection.

If a cutover fails, stop the new service, retain any new saves separately and restore the matching previous installation and private backup together. DCP6 account records require the new reader. Coordinate the client rollback on the same Windows channel and verify its hashes and service status again. Never rewind live character progress silently.

See the [Windows host guide](../games/dangerous_cavern/HOSTING.md) for account setup, the [0.4.8 release notes](DANGEROUS_CAVERN_0_4_8.md) for gameplay and verification, and the [Linux test host instructions](../games/dangerous_cavern/HOSTING_LINUX.md) for a separate qualification server.
