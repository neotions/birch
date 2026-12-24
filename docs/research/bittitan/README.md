# BitTitan pilot feedback study

## BitTitan 0.7.2 comparison

The 0.7.1 baseline `--playtest` log and images are in `artifacts/birch070/before/bit.log`
and `artifacts/birch070/before/bit/`. The baseline completed Sunspire as a pilot in
2,322 ticks and the 15-hit Gauntlet in 2,728 ticks. Its two Gauntlet wall runs and
air boost, 26.5208 m/s Skyhook release, six weapon slots, and offline stereo mixer
provide checks against presentation changes. The six 1280 × 720 AR screenshots
for idle, aiming and aimed in both missions had the same RGB (247, 247, 247) at
center and at the sampled side marks 11 pixels away from center.

The current comparison uses the shipped AR, SMG and hit assets for A. B layers a
short synthesized strike made from BitTitan's boot and reload cues onto the same
shots. C uses B's layered shots and a brief click made from the game's reload and
confirmation cues. D changes the click alone. Quiet and busy takes each contain
ten simulated hit/miss pairs, followed by six rapid SMG shots. The busy take uses
the current spatial incoming cue, footsteps and armor. The mixer checks its cue
counts and rejects clipping, drops or stale events. The script loudness-matches
each set of four WAVs using FFmpeg's EBU R128 meter, with headroom for peaks.

```powershell
& .tools/python/cmake/data/bin/cmake.exe --build --preset windows-release --parallel 1 `
    --target bittitan_audio_study -- /nodeReuse:false
python -B docs/research/bittitan/audition.py
```

The resulting WAVs and answer CSVs are under `artifacts/birch070/bittitan-audio/`.
Keep each answer sheet out of view during listening. Present the takes in shuffled
order at a fixed volume, on headphones and on speakers. Require at least nine
correct pairs out of ten, no decline from A, and a clear listening preference
before adopting another mix. BitTitan retains A pending those results. These
offline samples test the synthetic schedule and waveform, while `--playtest` and
`--basin-check` exercise the game's actual feed into the mixer and HUD.

The Windows Release fixture produced eight 26.5-second stereo takes, all at
−23.0 LUFS after matching. Every take mixed the scheduled event count, with zero
clipped samples, drops or stale events.

| Take | Quiet events | Busy events | Quiet peak | Busy peak |
| --- | ---: | ---: | ---: | ---: |
| A | 39 | 129 | 0.350 | 0.383 |
| B | 65 | 155 | 0.385 | 0.396 |
| C | 65 | 155 | 0.580 | 0.619 |
| D | 39 | 129 | 0.538 | 0.576 |

The visuals trial a centered focus dot and a short, outward pulse per confirmed
hit. `--check` samples the focus geometry at 720p, 1080p and 1440p, exercises the
pilot's practice contact and rejected shots, and checks opacity on consecutive hit
ticks. `--basin-check` checks private feedback when the shooter drains several
snapshots in one poll. Use the native replays for movement, combat and pose
comparisons. Live tracking, latency and listening require a Windows play session.

The Windows Release `--check`, `--playtest` and `--playtest-small` replays passed.
The center of the red area was (640, 360) in the 1280 × 720 aimed AR captures,
and (400, 300) at 800 × 600, in both missions. It measured four pixels square
in the larger captures and two pixels square in the smaller ones. The idle, reload
and stow captures showed the white center again. The 1080p and 1440p checks used
HUD vertices. The pilot's Sunspire result remained 2,322 ticks, Gauntlet remained
2,728 ticks with 15 hits, and the sampled Skyhook release remained 26.5208 m/s.

## Historical 0.5.0 study

14 December 2026 · Research only · Windows x64 · Source `04fd8414` (BitTitan 0.5.0 in
[CMake](../../../games/bittitan/CMakeLists.txt)). The game README describes earlier builds.

**Try C first against A.** Give the shot a short physical punch, give a confirmed hit
its own dry click, and keep one crisp red point in view while focusing. Keep moving
hip fire as accurate as it is. Start with the on-foot AR in both missions. The SMG is
the stress case for fast feedback. Leave damage, handling, simulation and Titans alone.

## 1 · What is there today?

I read the preference for the original MW2 over Black Ops, and Cold War over the
recent Modern Warfare games, as a request for immediate, readable feedback with
little interruption. Titanfall is the reference for keeping momentum and a wide view.
These are design priorities. No game assets or timings were taken from those titles.

- **The synth sound has two sources.** [The generator](../../../games/bittitan/audio.py)
  sweeps the main tone from 969 Hz toward 79 Hz over seeded noise. The 90 ms hit
  sound steps from 1,260 to 1,780 Hz. [Sound::step](../../../games/bittitan/sound.cpp)
  reuses one discharge for five pilot slots with different gains, for Titans and for
  enemies. Only the sniper gets a separate pilot shot. Incoming fire supplies a
  position, but the action asset defaults to zero range. The [mixer](../../../engine/src/audio.cpp)
  therefore centers it too. A louder version would still repeat and still blur who fired.
- **Hip fire is already precise.** [Mouse input](../../../games/bittitan/main.cpp)
  is consumed on a 60 Hz step. [Game::fire](../../../games/bittitan/game.cpp)
  traces the center of the camera view and checks the path from the offset start to
  that point. All five pilot ray slots have one ray and zero random spread, including
  the sniper. No movement or focus condition adds spread or gates a ready shot.
  Cover can still intercept it. Kick affects the next view after resolution.
  Focus changes zoom and the held pose. Mouse radians per count stay fixed, so
  near center a given mouse movement spans about 26% more pixels at the default
  AR zoom (73° to 61°, ratio of half-angle tangents).
- **There is no distinct focused reticle.** [The HUD](../../../games/bittitan/visuals.cpp)
  draws a light 2 × 2 center and three bars in both states. At rest in full focus,
  the AR's small sight block projects about **52 px right and 39 px down** from
  center at 1280 × 720. This is a calculation from the mesh, not evidence of
  misregistered hits. Its transformed center is (0.098, −0.073, 1.15) and focal
  length is 360 / tan(30.5°). Recoloring that block would give a false aim point.
- **The outcome already has an owner.** A successful damage application or newly
  accepted plate sets a hit flag and nine ticks of marker time. A wall impact
  makes particles without granting a hit. Several hits in a tick share a flag.
  The mixer consumes events each simulation step. Drawing sees the last step
  of a frame. The [co-op AR](../../../games/bittitan/game.cpp) has a separate
  outcome path and needs its own attribution checks before sharing any change.

## 2 · Challenge the audio-first idea

[Treyarch's Cold War beta notes](https://www.treyarch.com/game-intel/2020/10/The_Journey_from_Alpha_to_Beta)
describe work on sound layers, decay and hit indications alongside sight transitions.
[Respawn's controls interview](https://www.gamedeveloper.com/design/designer-interview-getting-i-titanfall-i-s-controls-just-right)
connects perceived movement to audio, animation and view motion.
[Prima's Titanfall 2 pilot guide](https://primagames.com/eguides/titanfall-2-eguide/multiplayer/pilot-fundamentals)
describes the visual tracking benefit of a wider view. BitTitan can offer that benefit
without copying a precision penalty. Two timing conflicts could survive a sound swap.

1. The marker opacity is min(1, ticks remaining × 0.2). With consecutive SMG hits four
   ticks apart, it goes 9, 8, 7, 6, 9. **The second hit has no visible onset** in
   that marker. With the AR's seven ticks it only fades to 60% before the next hit.
2. A ray can confirm instantly while its cosmetic tracer still travels. The native
   [Tracer::segment](../../../games/bittitan/game.hpp) probe reaches 10 and 30 game
   metres at ages 4 and 13 (67 and 217 ms). At 30 m the next AR shot can already
   have fired. A later sound would make confirmation slower. Test a brief contact
   accent at the resolved point on the original tick, then a shorter tracer if needed.
   Keep actual traveling projectiles tied to their real impact.

### Listening test

The original offline fixture sent the same 14 shots and six confirmations through
Birch in each 3.5 s section. First a miss and a hit with the identical shot sample,
then six AR beats (hits 2 and 5) and six SMG beats (hits 4–6). The rapid section
deliberately uses the same sound family to expose overlap. Compare A/B for the shot,
B/C for the hit, and A/D for the cheaper hit-only alternative.

| Start | Mix | Raw LUFS | Matched sample peak | First 10 ms | Below 500 Hz |
| --- | --- | ---: | ---: | ---: | ---: |
| 0.0 s · A | Current shot and tone | −22.19 | 0.372 | 19.7% | 66.1% |
| 3.5 s · B | Layered shot and current tone | −24.22 | 0.436 | 28.7% | 67.2% |
| 7.0 s · C | Layered shot and short click | −24.33 | 0.517 | 28.7% | 67.2% |
| 10.5 s · D | Current shot and short click | −22.32 | 0.398 | 19.7% | 66.1% |

The last two columns measure energy fractions of the first isolated miss over 250 ms.
The original study script matched whole sections to −20 LUFS, within 0.01 LU
after PCM export. B/C move more energy into the attack with a similar low-frequency
share. They are quieter before matching. Test their gain in a busy scene. These
numbers describe waveforms, not a listener preference.

Three takes combine [Kenney Impact Sounds 1.0](https://kenney.nl/assets/impact-sounds)
(CC0 wood, plate, punch and metal) with short generated reflections. The click uses
metal and glass. Its first 10 ms are quiet so the leading edge of the shot has space.
Both events are queued on the same tick. This changes cue texture **and** onset.
If C feels late, compare the same click with the lead-in removed. If B wins, keep the
original hit tone. If D is as satisfying as C, change only the hit first.

## 3 · Smallest in-game trial and decision rules

| Trial | Change one thing at a time | Evidence that would change the recommendation |
| --- | --- | --- |
| Sound | Use three preloaded AR takes through existing [GameSoundAsset IDs](../../../engine/include/birch/audio.hpp). Select once per accepted local shot. Keep other slots and incoming fire on their original route for the comparison. Then try the click for confirmed hits. | Shuffle ten miss/hit pairs at fixed volume. Require at least 9/10 correctly identified outcomes, no decline from A and a tactile preference on headphones and speakers. Repeat in Sunspire with enemy fire. If ownership remains ambiguous, test a separate spatial enemy cue before adding more local layers. |
| Moving hip fire | Keep the center visible throughout sprint, jump, slide and wall run. Use a short pulse in the outer marks on an accepted shot. Keep the center fixed and skip any extra camera shake or fake spread. | Compare identical input replays with clear and obstructed lines. Any ammo, cadence, hit, motion or plate-score change fails this presentation trial. If moving misses persist, log the two trace endpoints and compare against the camera before tuning accuracy. |
| Red dot | Fade the three bars away into a single centered red core with a dark rim, about 3 px across at 720p. Bring a thin, open frame around it from the held pose. Keep kick and bob out of the dot. Reverse smoothly on release, switch or reload. | At 720p, 1080p and 1440p, require ≤1 px center error, no duplicate point or obscuring frame during movement, and readable contrast on amber, sky and dark metal. If tracking still overshoots, separately audition about 0.80× focused AR mouse gain using the FOV ratio. |
| Response | First test the dot with current timing. The native focus phase crosses 50% at tick 7 and 90% at tick 15 (250 ms). If the transition drags, compare an AR-only rate of 22/s against 16/s, predicting 90% at tick 11 (183 ms). | Alternate five Gauntlet runs per condition after practice. Record raw time, misses, focus use and how often movement is interrupted. Keep current timing if the faster trial loses plates or makes rapid reversals feel abrupt. |
| Hit readability | Restart a short outward pulse on each confirmed hit, leaving the dot clear. Show the contact accent independently of tracer travel. | Two accepted SMG hits four ticks apart must show two distinct onsets at 60 fps. Wall, rejected input and duplicate plates get zero confirmations. Check a frame that consumes multiple ticks. If the pulse distracts, shorten the existing fade first. |

BitTitan owns the mix, sight art and cue decisions. Birch already supports 32
registered game cues, per-cue ranges and offline rendering. *(Note: as of Birch
0.7.1 / BitTitan 0.20.3, `kMaxGameSoundCues` is `96` with `94/96` registered;
see [issue #27](https://github.com/neotions/birch/issues/27).)* Preserve the dry hit
path when comparing clicks. A shot asset swap in the shared discharge file would
also change enemy and Titan sounds. Leave Fabric and the shared engine unchanged.

### Historical fixture and limits

The historical fixture references the retired `discharge.wav`. Its source is in the
repository history. The original run loaded the Kenney archive from
`artifacts/bittitan-feel/impact.zip` and checked its SHA-256.
The research-only Python environment used CPython 3.12.14, NumPy 2.3.5, SciPy 1.15.3,
SoundFile 0.13.1 and pyloudnorm 0.1.1. In this run the extra packages were isolated
in `artifacts/bittitan-feel/lib` on PYTHONPATH.

MSVC 14.44.35207. The real BitTitan `Sound::check` decoded and mixed all four
generated cues. All four synthetic schedules mixed 20/20 events with zero clipped
frames, queue drops, voice drops or stale events. Output is
`artifacts/bittitan-feel/BitTitan-ABCD.wav`, 14 s, stereo 48 kHz. Tooling tests
passed 18 with one POSIX skip. The fixture uses 800 frames per tick, master 0.75,
effects 0.67, no ambience and no device. It bypasses live input and event routing.
No full CMake build, CTest, GPU capture, live listening, co-op or hands-on play
was performed. The local comparison page uses magnified HUD sketches.

For an implementation, also run BitTitan `--check`, `--playtest DIR` and
`--playtest-small DIR`, focused audio, UI, animation and co-op tests, and a live
Windows session. Existing offline checks prove signal presence and some pose
changes. They cannot establish sight alignment, device latency or preference.
