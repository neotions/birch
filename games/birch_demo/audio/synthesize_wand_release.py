"""Synthesize Birch Demo's original wand release from fixed tones only."""

import math
from pathlib import Path
import struct
import wave

RATE = 48_000
FRAMES = 6_480
RELEASE = .025
REFERENCE_RMS = .073


def synthesize(voicing):
    root, upper, fifth = voicing
    # A few integer harmonics reinforce the chord without a bell's inharmonic ring.
    # Stronger upper harmonics last only through the release edge.
    partials = (
        (root, .96, .0145, .72),
        (upper, .69, .012, 2.35),
        (fifth, .40, .010, -.94),
        (2 * root, .83, .010, .10),
        (2 * upper, .56, .008, .72),
        (2 * fifth, .37, .007, 1.20),
        (3 * root, .41, .006, .30),
        (3 * upper, .26, .004, 1.26),
        (4 * root, .28, .003, .08),
        (5 * root, .21, .0022, .40),
        (7 * root, .16, .0018, .49),
    )
    output = []
    for i in range(FRAMES):
        age = i / RATE - RELEASE
        # Buildup and strike share phase-locked tones. The brief increase in
        # harmonics is the release: no noise, detuning motion, or pitch sweep.
        if age < 0.0:
            anticipation = math.sin(.5 * math.pi * (1.0 + age / RELEASE)) ** 3
            strike = 0.0
        else:
            anticipation = math.exp(-age / .0034)
            strike = -math.expm1(-age / .00062)

        held = .19 * anticipation * (
            math.sin(math.tau * root * age + .72)
            + .58 * math.sin(math.tau * upper * age + 2.35)
        )
        released = 0.0
        if age >= 0.0:
            released = strike * sum(
                gain * math.exp(-age / decay) * math.sin(math.tau * hz * age + phase)
                for hz, gain, decay, phase in partials
            )
        # A transparent final taper guarantees silence at the PCM boundary.
        tail = min(1.0, max(0.0, (FRAMES - 1 - i) / (RATE * .018)))
        output.append((held + released) * (.5 - .5 * math.cos(math.pi * tail)))

    rms = math.sqrt(sum(sample * sample for sample in output) / FRAMES)
    peak = max(map(abs, output))
    scale = min(REFERENCE_RMS / rms, .67 / peak)
    return [round(sample * scale * 32767) for sample in output]


if __name__ == "__main__":
    pcm = synthesize((440.00, 587.33, 659.25))
    path = Path(__file__).with_name("wand-release.wav")
    with wave.open(str(path), "wb") as wav:
        wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        wav.writeframes(struct.pack(f"<{len(pcm)}h", *pcm))
