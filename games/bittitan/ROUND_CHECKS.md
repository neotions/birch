# Bit Titans 0.17.0 round verification

## Checkout and build

The base is `afec7b6020463e48fdea313a3f29725c5a538d4b` (0.16.2). That revision already used a 600-point victory with a lead, a ten-second intermission and daylight rotation. Its first confirmed loadout started combat immediately. The earlier planning document described 300 points. The update keeps the checkout's 600-point rule.

The working tree also had active changes to solo modes, City Roam, weapons, vehicles and combat. These checks exercise the integrated tree. The launch menu in this build offers City Roam, Pilot's Gauntlet and the Firing Range alongside Domination. The older Sunspire and Cinder Harbor entries from the brief are absent in this configuration. The airspace suite still exercises the Harbor flight fixture.

Windows x64, Ryzen 9 5900X, Radeon RX 5700 XT, Visual Studio 2022 MSBuild 17.14.60, CMake `windows-release`. All binaries are in `build/windows-release/Release/`. I initially linked the client as `bittitan-review.exe` because the old client was running. The shared checkout subsequently produced an updated network build under the standard names. Use `bittitan.exe`, `bittitan_host.exe` and `bittitan_accounts.exe` together. All three report 0.17.0. The older review executable uses a different protocol. The existing external servers were left running.

The checks use private preferences, 4× MSAA, a 73° field of view and a 1,024 m render distance by default. The opening uses a separate wide view, then switches to the player's camera. The renderer logged the absence of `VK_EXT_headless_surface`. Native rendering and bitmap capture completed. All logs and raw frames referenced here are local to `artifacts/round-review/`.

## Round and network evidence

| Check | Observed outcome | Local log |
| --- | --- | --- |
| Dedicated admission and timing | Two client projections on opposite teams agreed on the live tick. A join at 12 seconds saw 180 ticks left. The lobby lasted 900 ticks, then the opening lasted 300. A bad kit and a disconnected reservation could not start a round. | `host18.log` |
| Dedicated results | Forced a tie and a lead, replaced a seat, checked the original final name and kills, and retained confirmed gear through Cinder Basin → Downtown → Cinder Basin. | `host18.log` |
| Packet bounds | With 24 long names, the largest measured live update was 4,041 public and 528 private bytes. Results used 2,396 and 528 bytes. Both limits are 4,096 bytes each. The reader rejected malformed phase, timer and protocol data and ignored an earlier snapshot. | `host18.log` |
| Full private matches | Connected 24 loopback clients, checked reconnection and bot fill, then ran the simulation to 277–601 on Downtown and 603–185 on Cinder Basin. Both maps saw captures on B, C and D and a vehicle deployment. Private results stayed open until replay. | `host17.log` |
| Ticket expiry | Started a fresh local host with `--account-pipe --domination`. Requested a ticket twice for test account 1, filled reservations 2 through 24, then tried 25. The host rejected the duplicate and overflow. After 16 seconds both 1 and 25 could get tickets again. The test stopped its own host. | `expiry18.log` |
| Slow client | Prior-round input left a bot covering the seat. A current-round acknowledgement handed it back without resetting the phase. Delayed turns and resume passed in both rooms. | `turn18.log` |

The complete two-map simulation in `host17.log` includes the aircraft death-camera correction. The standard host rerun in `host18.log` also passed both dedicated rotations and the full Downtown match. Dedicated timing uses the native ticket, input and snapshot paths directly. It does not go through an external sign-in provider. The private test uses actual local sockets for admission and reconnect, then advances the simulation without waiting for wall-clock gameplay.

## Client, classes and presentation

- The loading checks force a cancelled build, a failed build, an interrupted terrain upload and a retry. The previously paused solo run retains its tick and position. The roster replay selects gear, backs out, confirms, changes gear during results and replays on Downtown.
- The gameplay checks cover the five-metre boundary, the last eligible tick, the 15-second cutoff, opening time, first shot, respawn, the fixed pistol, Pilot and vehicle transfers, deployment cost and the shared Goliath. See [class definitions and future choices](CLASSES.md).
- The SDL replays cover title navigation, aiming, shooting, reloading, traversal, settings and pause. The weapon captures use non-hostile targets so enemy fire cannot interrupt a long charge. The audio check mixes the weapon and confirmation samples offline.
- The 800 × 600, 1280 × 720 and 1920 × 1080 Domination captures include map loading, the roster, both flyovers, the first-person countdown and results. The small menu check also runs at 800 × 550. The [six gallery frames and store description](ITCH.md) use staged game actors and test names.

### Local evidence

| Checks | Result and log files |
| --- | --- |
| Focused CTest | All eight passed. Physics, lobby, lobby example, motion, airspace, co-op acceptance, Fabric validation and headless Fabric are in `ctest17.log`. |
| Client and controls | `check18.log`, `controls18.log`, `play18.log` and `playmini18.log` passed. The last two render 1280 × 720 and 800 × 600. |
| Menu and settings | `menu18.log` and `menumini18.log` passed. Look in the matching directories for the title, online selection, settings and paused run. |
| Five-player City Roam | `city18.log` passed. This includes duplicate accounts, reused tickets, all chassis, late joins and input expiry. |
| Domination views | `small18.log`, `hd18.log` and `maps18.log` passed. The six 1080p bitmaps from the standard client matched the earlier gallery sources byte for byte. The local `Bit-Titans-0.17.0-itch.zip` contains only the PNGs and the player-facing copy. All seven archived files matched their sources. |
| Repository checks | The 19 tooling tests passed. The pinned formatter reported violations in 182 files and stopped `scripts/check.py --preset windows-release`. The airspace file had 34 formatter diagnostics at the base and 31 after formatting the changed lines. See `quality.log`, `format-base.log` and `format-current.log`. |
| Full Windows build and tests | Running `scripts/check.py --preset windows-release --skip-format` passed with 582 tests passed, zero failures, one skipped licensed font check and one disabled weather benchmark. See `quality-tests.log`. |

Failures during integration included an old aircraft repair expectation, a crash in the multiplayer airspace fixture and a missing camera target on timed aircraft loss. A rebuild with matching sources and the corrected fixtures passed. The updated tests also distinguish two stacked score awards, use the full weapon list and cover the full warning period before an aircraft loss. The final audio test passed with the integrated Heavy AR mix. The playtest screenshots showed a stationary Pilot getting killed during the Charge Rifle check, which now runs on the Firing Range.

### Menu timing comparison

The old client and review client ran `--menu-check` four times each at 1280 × 720, alternating order. A PowerShell stopwatch measured process start to the first complete `start.bmp`, polling at approximately 5 ms intervals. The table excludes each first run and reports the median of the next three. Peak working set covers the whole menu replay, including its later pause fixture. See `menu-timing-dcf5a30a592b4b1887b9bb3ebf1d1ff8/timing.csv`.

| Build | First title bitmap | Peak working set |
| --- | ---: | ---: |
| 0.16.2 | 490 ms | 117.4 MiB |
| 0.17.0 | 400 ms | 116.3 MiB |

These numbers include capture overhead. Time to interactive control, worst loading frame, full-match memory and display latency remain unmeasured.

## Reproduce in the existing checkout

Run in PowerShell at the repository root with the game closed. These commands use the matching standard client and host.

```powershell
$cmake = '.tools/python/cmake/data/bin/cmake.exe'
$ctest = '.tools/python/cmake/data/bin/ctest.exe'
& $cmake --preset windows-release
& $cmake --build --preset windows-release --parallel 2 --target bittitan bittitan_host birch_lobby_example net_lobby_tests bittitan_motion_tests bittitan_airspace_tests bittitan_coop_acceptance_tests physics_tests fabric -- /nr:false
& $ctest --preset windows-release -R '^(net_lobby(_example)?|bittitan_(motion|airspace|coop_acceptance)|physics|validate_fabric|headless_fabric)$' --output-on-failure
$bin = 'build/windows-release/Release'
$client = "$bin/bittitan.exe"
$evidence = 'artifacts/round-review-' + [guid]::NewGuid().ToString('N')
New-Item -ItemType Directory -Path $evidence
& "$bin/bittitan_host.exe" --domination-check
& "$bin/bittitan_host.exe" --turn-check
& $client --check
& $client --domination-controls-check
foreach ($option in 'menu-check','menu-check-small','playtest','playtest-small','basin-check','domination-views','domination-views-small','domination-views-hd') {
    & $client "--$option" (Join-Path $evidence $option)
    if ($LASTEXITCODE) { throw "$option failed" }
}
```

## Remaining release checks

Run two interactive Windows clients with an isolated, matching Discord service. Check browser cancellation, the client’s retry screen after an expired ticket, a live join on either map, loss of the last connected Pilot and rejoining while a map is still uploading. Verify camera clearance and countdown sound on both teams at high and low frame rates, physical gamepad input, and the normal launch route with saved settings.

The extracted package smoke test, external deployment and itch.io publishing were outside this verification run. Deploy matching client, host and account service versions together.
