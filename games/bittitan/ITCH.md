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

Push the release commit to `Release/Bit-Titans/Windows`. The [release workflow](../../.github/workflows/bittitan-windows.yml)
builds `bittitan` on Windows x64 and runs the [packager](../../scripts/package-bittitan-itch.ps1).
It extracts the verified ZIP and pushes the client folder to `neotions/bit-titans:windows`.
It then publishes the original ZIP and its SHA-256 checksum as the latest [GitHub Release](https://github.com/neotions/birch/releases).
The tag includes the game version and the first 12 characters of the commit SHA.

- Set the Actions repository secret `ITCH_API_KEY` to a Butler key with access to the project.
- Set the Actions variable `BITTITAN_MULTIPLAYER_JSON` from the new production
  `bittitan-multiplayer.json`. Set `BITTITAN_022_PRODUCTION_FINGERPRINT` to the
  independently verified production fingerprint. The workflow no longer
  reuses an earlier download. Keep private server files on the host.
- Coordinate the matching [server update](HOSTING.md) separately. Both public
  downloads contain only the client package.
