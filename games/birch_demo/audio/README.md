# Hazardous Realm night ambience

These two spatial loops are original procedural game audio: a thin insect bed
with short stridulating trills, and intermittent understory frog-like calls.
They are stylized, not wildlife recordings or identifiable species. No downloaded
audio is included. Creek emitters use Birch's existing water ambience.

The demo composes 11 seconds of mono 48 kHz PCM per layer once at startup.
The mixer accepts them as immutable game-owned assets and runs its ordinary
spatial voices. No synthesis, file I/O, or asset allocations happen in the
simulation ticks or mixer callback. Clip IDs are local to the demo's audio bank.

## Hit confirmation

`hit-confirm.wav` is an original Birch Demo UI sound, with no recordings or
external samples. It ships as 50 ms of mono 48 kHz signed 16-bit PCM
and is synthesized offline with the adjacent `synthesize_hit_confirm.py`.
A single dry pressure pulse and quiet surface texture are low-passed at 880 Hz. No pitched ring.

`wand-release.wav` is a separate original Birch Demo cue. The adjacent
`synthesize_wand_release.py` renders 135 ms of mono 48 kHz signed 16-bit PCM.
Fixed-frequency tones build quietly into a compact chord. Extra harmonics
shape the release edge and decay quickly. It uses no recorded samples,
noise, pitch sweep, echo, or reverb.

## Dangerous Realm cave ambience

The original cave loop is a filtered air bed and occasional soft stone ticks,
synthesized once at startup. The demo places three spatial sources on the cave
route; the shared mixer handles distance, listener orientation and levels.
