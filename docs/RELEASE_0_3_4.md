# Birch 0.3.4-alpha

World mode has sound. Walk across the Cove house floor and out onto the trail
to hear the difference between wood, grass and gravel. Wading adds wet footsteps
and a short entry splash. Follow Crossroads Creek to hear the drops and the
quieter pond shoreline. Diving muffles world sound while leaving the menu
sound dry. The common loon can call while surfaced. Calls are rare and come from
the animal's actual position.

Escape opens **Master volume**, **Effects volume**, **Ambience volume** and
**Audio output**. Use **8**, **9**, **0** and **F11** respectively or choose the
rows with the mouse. Volume steps are 25%. Audio levels carry through returns
to the picker during the same run. **F9** requests one call from a resident
surfaced loon. **F10** prints mixer counters and world cue/source diagnostics.
Launch flags include `--audio-off`, `--audio-mono`, and `--audio-stats`.

## Audio boundary

The fixed simulation publishes ordered, tick-stamped contact facts separately
from the latest listener and source snapshot. Grounded travel drives the step
cadence. The creek's sources are limited to a few stable stretches and drops
on the real liquid path. Pond shore sources are inside the playable bounds.
There is no renderer or audio-device feedback into movement, creatures or water.

The shared native mixer prepares PCM before device startup, mixes up to 32 voices
at 48 kHz, and handles spatial gain, mono, and submerged filtering. A small
single-producer queue carries one-shots and a three-slot mailbox carries the
newest control snapshot. Realm changes fade away voices from the old session.
The device adapter receives only interleaved samples. Windows uses pinned
miniaudio 0.11.23 by default, and `-DBIRCH_AUDIO_BACKEND=null` removes its native
build dependency. An unavailable playback device leaves the game playable in
silence. The existing browser adapter stays silent.

A no-device baseline can be saved by setting `BIRCH_AUDIO_BASELINE` to an
existing output directory and running `audio_tests --gtest_filter=AudioMixer.OfflineBaseline`.
The WAV and per-block CSV measure the mixer independently of the audio device.
The optional native `--audio-stats` output reports the opened device format,
actual mixer block size, budget ratios, and drops. It does not report operating
system underruns or end-to-end latency. Listening and device-switching checks
belong in the hardware playtest.

[Audio sources and editing details](../engine/assets/AUDIO_SOURCES.md)
