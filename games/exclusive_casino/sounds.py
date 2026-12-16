"""Synthesize the cabinet, felt and reward cues as Birch mixer clips."""
import math
from pathlib import Path
import random
import struct
import sys
import wave

RATE = 48000
OUT = Path(sys.argv[1])
rng = random.Random(44)


def render(name, length, notes):
    pcm = [0.] * round(length * RATE)
    for delay, hz, decay, gain in notes:
        start = round(RATE * delay)
        for i in range(start, min(len(pcm), start + int(6 * RATE * decay))):
            t = (i - start) / RATE
            tone = math.sin(math.tau * hz * t) if hz else rng.uniform(-1, 1)
            pcm[i] += tone * gain * math.exp(-t / decay) * min(1, t * 900)
    with wave.open(str(OUT / (name + ".wav")), "wb") as clip:
        clip.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        clip.writeframes(b"".join(struct.pack("<h", int(30000 * math.tanh(v))) for v in pcm))


render("click", .17, [(0, 1300, .02, .42), (.017, 1900, .018, .28)])
render("card", .27, [(0, 0, .047, .26), (.05, 188, .034, .5)])
render("bell", 1.08, [(t, hz, .19, .27) for t in (0, .19) for hz in (820, 1264, 1711)])
render("swish", .24, [(.01, 0, .063, .13), (.05, 166, .031, .1)])
render("thump", .29, [(0, 0, .024, .37), (.009, 96, .061, .72), (.04, 63, .046, .5)])
render("dice", .81, [(t, pitch, .015, gain) for pitch in (0, 790, 1385)
                      for t, gain in [(.03, .31), (.08, .38), (.24, .43), (.31, .29),
                                      (.44, .24), (.48, .2), (.57, .14), (.67, .09)]])
render("reel", 1.72, [(i * .07, 360 + (i % 5) * 45, .021, .33) for i in range(23)] +
       [(t, hz, .072, .44) for t, hz in zip((.87, 1.28, 1.67), (660, 880, 1100))])
render("wheel", 2.41, [(i * .02 + .00061 * i * i, 910 - i * 7, .009, .39) for i in range(48)])
for name, notes in {"win": [523, 659, 784, 988, 1046, 1318], "loss": [311, 294, 220],
                    "push": [440, 440], "stamp": [880, 1109, 1320]}.items():
    render(name, 1.3, [(.092 * i, hz, .16, .39) for i, hz in enumerate(notes)])
