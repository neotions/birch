"""Render BitTitan's original one-shots as mono PCM for Birch's action slots."""
import math
from pathlib import Path
import random
import struct
import sys
import wave

RATE = 48000


def write(directory, name, duration, tone):
    rng = random.Random(731)
    noise = phase = 0.0
    frames = bytearray()
    for index in range(round(duration * RATE)):
        t = index / RATE
        noise += 0.21 * (rng.uniform(-1, 1) - noise)
        frequency, tonal, grit = tone(t)
        phase += math.tau * frequency / RATE
        sample = tonal * (math.sin(phase) + 0.18 * math.sin(phase * 2)) + grit * noise
        edge = min(1.0, t * 850, (duration - t) * 100)
        frames.extend(struct.pack("<h", round(30400 * math.tanh(sample) * edge)))
    with wave.open(str(directory / (name + ".wav")), "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(frames)


def render(directory):
    directory.mkdir(parents=True, exist_ok=True)
    exp = math.exp
    write(directory, "discharge", 0.23, lambda t: (
        79 + 890 * exp(-75 * t), 1.1 * exp(-22 * t), 3.2 * exp(-36 * t)))
    write(directory, "rupture", 0.64, lambda t: (
        42 + 100 * exp(-17 * t), 0.95 * exp(-7 * t), 3.6 * exp(-8 * t)))
    # Short fractured transient, falling body and two quiet machinery reflections.
    write(directory, "sniper", 0.48, lambda t: (
        53 + 105 * exp(-21*t) + 1580 * exp(-240*t),
        1.12 * exp(-12*t) + (0.13 * exp(-18*(t-.12)) if t>.12 else 0),
        6.1 * exp(-119*t) + 1.4 * exp(-25*t) +
        sum(.65 * exp(-34*(t-delay)) for delay in (.091,.164) if t>delay)))
    write(directory, "confirm", 0.09, lambda t: (
        1260 if t < 0.028 else 1780, 0.37 * exp(-35 * t), 0.08 * exp(-52 * t)))


if __name__ == "__main__":
    render(Path(sys.argv[1]))
