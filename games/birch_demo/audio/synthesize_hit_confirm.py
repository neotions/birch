"""Render the demo's dry, felt-like hit confirmation without external audio."""

import math
from pathlib import Path
import random
import struct
import wave

RATE = 48_000
FRAMES = 2_400  # 50 ms including a fade to digital silence.
LOW_PASS_HZ = 880.0
PEAK = .40


def contact(t, center, band):
    # A zero-area pressure impulse, not a repeating oscillator. The broad
    # lobes give a little weight without a ringing pitch or falling note.
    phase = math.pi * band * (t - center)
    return (1.0 - 2.0 * phase**2) * math.exp(-phase**2)


def render(critical=False):
    rng = random.Random(6971 if not critical else 9723)
    low = mid = 0.0
    a_low, a_mid = (1.0 - math.exp(-math.tau * f / RATE) for f in (220, 700))
    source = []
    # Pre-roll the quiet surface texture so no filter startup is audible.
    for i in range(-480, FRAMES):
        noise = rng.uniform(-1.0, 1.0)
        low += a_low * (noise - low)
        mid += a_mid * (noise - mid)
        if i < 0:
            continue
        t = i / RATE
        body = (.57 * contact(t, .0063, 345) + .20 * contact(t, .0070, 205)
                + .23 * contact(t, .0061, 650))
        if critical:
            # A denser single contact: a low shoulder and a higher transient,
            # close enough to read as one hit, not a double tap or pitched cue.
            body = (.47 * contact(t, .0063, 390) + .40 * contact(t, .0075, 240)
                    + .20 * contact(t, .0059, 785))
        texture = .82 * (mid - low) * math.exp(-t / .007)
        start = math.sin(.5 * math.pi * min(1.0, t / .0034))**2
        end = math.sin(.5 * math.pi * min(1.0, max(0.0, (.045 - t) / .012)))**2
        source.append((body + texture) * start * end)

    # Gaussian FIR: -3 dB at 880 Hz, about -15.5 dB at 2 kHz. Symmetric
    # taps keep the attack in place and don't color the tail with ringing.
    cutoff = 1010.0 if critical else LOW_PASS_HZ
    sigma = RATE * math.sqrt(math.log(2.0)) / (math.tau * cutoff)
    half = math.ceil(5.0 * sigma)
    taps = [math.exp(-.5 * (j / sigma)**2) for j in range(-half, half + 1)]
    gain = sum(taps)
    padded = [0.0] * half + source + [0.0] * half
    signal = [sum(padded[i + j] * w for j, w in enumerate(taps)) / gain
              for i in range(len(source))]
    signal[0] = signal[-1] = 0.0
    scale = (0.47 if critical else PEAK) / max(map(abs, signal))
    return struct.pack(f"<{len(signal)}h", *(round(s * scale * 32767) for s in signal))


if __name__ == "__main__":
    for name, critical in (("hit-confirm.wav", False), ("hit-critical.wav", True)):
        with wave.open(str(Path(__file__).with_name(name)), "wb") as wav:
            wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            wav.writeframes(render(critical))

