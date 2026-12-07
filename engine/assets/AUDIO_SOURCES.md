# Birch World audio sources

- **Loon call.** U.S. Fish and Wildlife Service, common loon (*Gavia immer*).
  The Wikimedia copy identifies this as a U.S. federal employee's official work,
  in the U.S. public domain. Checked 2026-12-04. The upstream Ogg (SHA-256
  `28e0bbcf0f0e2c49f7d694d76d289a61fd2e272dd80226557de056516a914614`) was
  trimmed from 00:16.95 for 1.27 seconds, high-passed at 100 Hz, given short
  edge fades, and converted to 48 kHz 16-bit mono PCM WAV. The shipped SHA-256
  is `b5ff93897c1cc299a979ccb68182e4e87ce5ffbe3e9a55f64908056124aaa19c`.
  [Source and public-domain notice](https://commons.wikimedia.org/wiki/File:Loons.ogg)
- **Contact variations, water beds and UI tick.** Original Birch waveform
  definitions in `engine/src/audio.cpp`. Prepared once into PCM before playback.
