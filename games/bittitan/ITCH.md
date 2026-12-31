# Bit Titans

Grapple above a Downtown street, drop into the capture ring and hold it long enough to call in a Titan. When the walker lands, climb aboard and turn its guns on the next objective.

**Domination is a 16v16 fight over five objectives.** Each point you hold scores every five seconds. The first team to reach 600 with a lead wins. An occupied walker counts twice as much as a Pilot in the ring, but a Pilot can take the rooftops, wall-run past a choke point or slip out of a parked Titan to fight on foot.

**Roam** is a solo field for trying out pilot movement. Practice jumps and slides on flat ground, with no clock, enemies or sign-in.

## Pick your route

- **Downtown** puts the fight on several floors. Cross the subway, defend the station or ride a glass lift to the sky garden above the canal.
- **New Eden** takes the fight to Mars. Cross the Garden or push through the rover workshop to capture A.
- **Olympus** puts you on the slopes of a volcano. Ride a freight lift or vault across the launch deck.

Pick a primary weapon and an anti-Titan weapon. Your pistol comes with you. Earn 20 meter points through captures and combat, press **T**, choose a Titan and aim at clear ground. Fire to call it in, then hold **F** nearby to board.

## How to play on Windows

Choose **Domination** or the featured **24/7** room. Sign in through Discord in your browser when prompted. New players choose their pilot name after signing in. Open **Level** to change it later.

The first confirmed loadout starts a 15-second lobby. Bots cover open seats. Between rounds, check the final standings, press **Tab** to see the next roster or **L** to change gear. The next map opens after 15 seconds with a ready player.

Public matches start with a two-second flyover and a three-count at spawn. Want to practice first? Try **Pilot's Gauntlet** for movement or the **Firing Range** for weapons.

---

## Gallery order and alt text

1. [A Pilot faces a Sledge in a Downtown street.](itch/01-downtown.png)
2. [A Pilot swings above Downtown on a grapple line.](itch/02-grapple.png)
3. [An Orion fires its Rivet Driver at an enemy Titan.](itch/03-orion.png)
4. [Red and blue Pilots and walkers contest the runway capture ring.](itch/04-runway.png)
5. [The daylight flyover shows Cinder Basin's summit, forest and runway.](itch/05-cinder-basin.png)
6. [The results screen shows the final standings and the next map countdown.](itch/06-results.png)

## Capture notes for the team

The six 1920 × 1080 PNGs are lossless exports of native `--domination-views` frames. The action shots use staged in-engine actors and cameras. The results fixture uses the game's victory transition with test names and scores. The flyover comes from the private loopback opening. No account details or future perks appear in the gallery.

| Gallery position | Source frame |
| --- | --- |
| 1 | `gallery-01.bmp` |
| 2 | `gallery-02b.bmp` |
| 3 | `gallery-03.bmp` |
| 4 | `gallery-04.bmp` |
| 5 | `basin-opening-0.bmp` |
| 6 | `gallery-06.bmp` |

The player-facing copy ends above the gallery order. Check that the matching account helper and hosts have been deployed before publishing online instructions.

## Publish the Windows client

Before the main build, prepare [versioned patch notes](../../docs/PATCH_NOTES.md) against the last completed itch.io Windows build. See [0.23.2](patch-notes/0.23.2.md).

The [main workflow](../../.github/workflows/bittitan-main.yml) builds and tests
both platforms on BT and shared changes. A DC-only commit has no BT candidate and cannot be promoted. Each successful qualifying push publishes an image by commit and a
`bit-titans-main-<full-commit>` prerelease containing the Windows ZIP, SHA-256
checksum and attested build record. These downloads use the public multiplayer
settings. Temporary Actions artifacts expire after seven days. Promotion uses
the prerelease, registry and successful workflow run, so retain all three.

For Bit Titans 0.23.2 on Birch 0.8.1, check `version` and `engine_version`
in `bittitan-build.json`. The Windows job reads the engine version from the
extracted client. The Linux image must match both values before publication.
GitHub attests the record containing the client SHA-256, server digest and
source commit. This does not add Windows Authenticode signatures to the EXEs.
See the [K3s rehearsal checks](HOSTING.md#verify-the-0230-candidate).

### Repository setup

- Set the Actions repository secret `ITCH_API_KEY` to a Butler key with access to the project.
- Set the Actions variable `BITTITAN_MULTIPLAYER_JSON` from the new production
  `bittitan-multiplayer.json`. Set `BITTITAN_PRODUCTION_FINGERPRINT` to the
  independently verified production fingerprint. Keep private files on the host.
  Set these once. The existing pin remains supported across game releases.
- Allow the repository workflow to write the GHCR package and Releases and
  issue artifact attestations. Check package visibility and grant operators
  pull access. Restrict pushes to both branches to trusted maintainers. The
  release branch runs the workflow from its pushed commit.

### Promote a tested commit

1. Choose a successful Bit Titans main run. Test its extracted ZIP on Windows
   and verify compatibility with the [live server](HOSTING.md). Neither
   workflow deploys the server. Use only commits containing the new promotion
   workflow. Older commits can run the previous release procedure.
2. Fetch the branches and confirm the release branch can fast-forward.
   Replace `FULL_SHA` below with the tested 40-character commit ID. Stop if
   the ancestry check fails. Do not merge, squash or force-push.

```sh
git fetch origin
git merge-base --is-ancestor origin/Release/Bit-Titans/Windows FULL_SHA
```

3. When ready to publish to players, run
   `git push origin FULL_SHA:refs/heads/Release/Bit-Titans/Windows`.
   The [promotion workflow](../../.github/workflows/bittitan-windows.yml)
   verifies the exact main run, attestation, image digest, ZIP and current
   public settings. Butler uploads the extracted files to
   `neotions/bit-titans:windows`. The original ZIP and checksum become the
   latest [GitHub Release](https://github.com/neotions/birch/releases) under
   `bit-titans-v<version>-windows-<first-12-sha>`.

4. Run `butler status neotions/bit-titans:windows`. Wait for a completed build at the promoted version. Confirm public multiplayer compatibility, then [publish and verify the devlog](../../docs/PATCH_NOTES.md#when-publishing) with authorization. Record the build ID and post URL separately. If only the post is missing, resume there.

### Recovery

- If main is still building, wait for success and rerun the failed promotion
  while the release branch still points to that commit. A new merge SHA,
  changed settings or missing provenance requires a matching tested build.
- For a failed main upload, rerun failed jobs to reuse the original tested
  artifacts. Investigate conflicting files or image IDs before proceeding.
  If those artifacts expired and a fresh build differs, use a new commit.
- If Butler succeeded but GitHub failed, itch.io may already be live. Check
  both channels and rerun the same promotion. Butler uses `--if-changed`.
  Matching drafts can resume. A matching published release skips both writes.
