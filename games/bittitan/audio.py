"""Build original mono one-shots for the BitTitan mixer."""
import math
from pathlib import Path
import random
import struct
import sys
import wave

RATE = 48000


class Clip:
    def __init__(self, name, seconds):
        self.name = name
        self.frames = [0.] * round(seconds * RATE)
        self.rng = random.Random(name)

    def layer(self, delay, decay, gain, hz=0, drop=0, noise=0, attack=.001):
        """A falling resonator or band-limited burst with an exponential tail."""
        phase = low = bass = 0.
        start = round(delay * RATE)
        for i in range(start, min(len(self.frames), start + round(decay * 7 * RATE))):
            t = (i - start) / RATE
            if noise:
                low += noise * (self.rng.uniform(-1, 1) - low)
                bass += .015 * (low - bass)
                sample = low - bass
            else:
                phase += math.tau * (hz + drop * math.exp(-t * 6 / decay)) / RATE
                sample = math.sin(phase)
            self.frames[i] += sample * gain * math.exp(-t / decay) * min(1., t / attack)

    def save(self, directory):
        pcm = bytearray()
        for i, value in enumerate(self.frames):
            fade = min(1., (len(self.frames) - i) / 720)
            pcm.extend(struct.pack("<h", round(29200 * math.tanh(value) * fade)))
        with wave.open(str(directory / (self.name + ".wav")), "wb") as output:
            output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            output.writeframes(pcm)


def footsteps(directory):
    # Short, filtered contacts. Vary the pressure and the delay to the scuff,
    # keeping the falling pitch and ringing metal of the collapse out of the gait.
    for suffix, weight, scuff in [("", 1., .025), ("2", .92, .032), ("3", 1.04, .021)]:
        c = Clip("boot" + suffix, .14)
        c.layer(0, .015, .49, 116 * weight, attack=.004)
        c.layer(.002, .019, 2.5, noise=.054, attack=.004)
        c.layer(.007, .013, .51, noise=.23, attack=.003)
        c.layer(scuff, .018, .76, noise=.118, attack=.009)
        c.save(directory)

        c = Clip("tread" + suffix, .24)
        c.layer(0, .035, .65, 53 * weight, attack=.008)
        c.layer(.004, .021, .28, 91 * weight, attack=.005)
        c.layer(.003, .032, 3.1, noise=.032, attack=.006)
        c.layer(scuff * 1.6, .020, 1.15, noise=.073, attack=.007)
        c.save(directory)


def pilot_shots(directory):
    # Short, bright attacks survive the mixer's ~3 ms voice fade-in. Keep the
    # low punch separate from the much longer, scattered outdoor reflections.
    for name, hz, body, air, edge, return_at in [
        ("ar", 85, .035, .085, .71, .043),
        ("smg", 116, .022, .049, .84, .029),
        ("sniper", 49, .073, .215, .59, .128),
        ("lmg", 65, .046, .114, .51, .054),
        ("dmr", 73, .050, .134, .68, .072),
        ("rocket", 46, .092, .171, .21, .090),
        ("sparrow", 82, .041, .136, .16, .112),
    ]:
        # Change the texture and timing across a burst without spending extra
        # mixer voices or replaying a single identical sample at high cadence.
        variants = ("", "2", "3") if name in ("ar", "smg", "lmg") else ("",)
        for suffix in variants:
            c = Clip(name + suffix, .17 + 4 * air)
            pitch = hz * c.rng.uniform(.965, 1.035)
            c.layer(0, .007, 2.3, noise=edge, attack=.0002)
            c.layer(.003, .011, 2.9, noise=edge * .66, attack=.0003)
            c.layer(.004, body, 1.40, pitch, pitch * .8)
            c.layer(.006, body * .57, .74, pitch * 2.12, 84)
            c.layer(.004, body * .96, 5.1, noise=.081)
            c.layer(.009, body * .71, 2.0, noise=edge * .37)
            c.layer(.012, .008, .48, 520 + pitch * 2, 70)
            # Two hard mechanical contacts, then a much darker wash.
            at = return_at * c.rng.uniform(.94, 1.06)
            c.layer(at, .009, .86, noise=.62, attack=.0003)
            c.layer(at + .002, .008, .21, 930 + pitch * 4)
            c.layer(at + .011, .006, .58, noise=.37)
            c.layer(.018, air, 2.7, noise=.035, attack=.014)
            for delay, gain in ((.033, 1.15), (.078, .82), (.141, .53)):
                c.layer(delay * c.rng.uniform(.9, 1.1), air * .64, gain,
                        noise=edge * .22, attack=.003)
            c.save(directory)


def airspace(directory):
    # Short takes fit inside the rotary gun's rapid cadence. The separate
    # run-down cue plays only on the trailing edge of the whole burst.
    for suffix, hz in [("", 111), ("2", 118), ("3", 105)]:
        c = Clip("rattler" + suffix, .114)
        c.layer(0, .009, .98, noise=.73)
        c.layer(.002, .020, .82, hz, 144)
        c.layer(.004, .018, 1.4, noise=.16)
        c.layer(.023, .008, .18, 1080 + 2 * hz, 430)
        c.save(directory)

    c = Clip("spinup", .19)
    c.layer(0, .18, .47, 548, -443, attack=.026)
    for at in (.003, .043, .077, .106, .126):
        c.layer(at, .007, .37, noise=.37)
    c.save(directory)
    c = Clip("rundown", .48)
    c.layer(0, .32, .14, 92, 482)
    for at in (.003, .039, .081, .138, .218, .334):
        c.layer(at, .014, .52, noise=.48)
    c.save(directory)

    c = Clip("hammer", .52)
    for delay, gain in [(0, 1.), (.088, .24)]:
        c.layer(delay, .017, 1.71 * gain, noise=.66)
        c.layer(delay + .002, .067, 1.33 * gain, 59, 141)
        c.layer(delay + .006, .094, 3.15 * gain, noise=.065)
    for delay, hz in [(.164, 298), (.230, 173)]:
        c.layer(delay, .018, 1.23, noise=.49)
        c.layer(delay, .024, .39, hz, 355)
    c.save(directory)

    # Close, dry crack and a heavy cabin thump. Leave a gap in the tail
    # for the separate impact, then a quieter pair of mechanical contacts.
    c = Clip("colossus", 1.12)
    c.layer(0, .010, 2.9, noise=.58, attack=.00025)
    c.layer(.003, .029, 3.9, noise=.24, attack=.0004)
    c.layer(.004, .074, 1.58, 60, 74)
    c.layer(.005, .048, .88, 112, 82)
    c.layer(.008, .083, 5.0, noise=.072)
    c.layer(.014, .112, .70, 44, 19, attack=.006)
    for at, gain in [(.027, 1.8), (.052, 1.42), (.089, 1.0)]:
        c.layer(at, .048, gain, noise=.115, attack=.002)
    for at, hz in [(.48, 177), (.61, 94)]:
        c.layer(at, .012, 1.24, noise=.32)
        c.layer(at + .002, .031, .42, hz, 50)
        c.layer(at + .008, .038, 1.4, noise=.049)
    c.save(directory)
    c = Clip("thunder", 1.45)
    c.layer(0, .028, 2.36, noise=.16)
    c.layer(.006, .139, 1.08, 45, 43)
    c.layer(.016, .134, 4.10, noise=.073)
    c.layer(.044, .204, 2.8, noise=.035, attack=.018)
    for at, gain in [(.087, 1.8), (.166, 1.52), (.258, .88), (.397, .54)]:
        c.layer(at, .127, gain, noise=.057, attack=.01)
    c.save(directory)

    c = Clip("longbow", .88)
    c.layer(0, .013, 2.48, noise=.87)
    c.layer(.003, .054, 1.19, 91, 260)
    c.layer(.002, .14, .51, 378, 3040)
    c.layer(.012, .21, 1.71, noise=.052)
    c.layer(.266, .074, .18, 770, -590)
    c.layer(.341, .019, .94, noise=.51)
    c.save(directory)

    # Acquisition rises, defender warnings fall. The urgent double chirp
    # remains distinct from both the sight toggle and the hit confirmation.
    for name, tones in [
        ("acquire", (673,)),
        ("locked", (825, 1238)),
        ("tracked", (459, 370)),
        ("urgent", (1024, 775, 1024)),
        ("optics", (1680, 2180)),
        ("thermal", (394, 591, 785)),
        ("expire", (940, 706)),
    ]:
        c = Clip(name, .092 + .056 * len(tones))
        for i, hz in enumerate(tones):
            c.layer(.056 * i, .034, .53, hz, attack=.004)
            c.layer(.056 * i, .02, .14, 2 * hz, attack=.006)
        c.save(directory)


def render(directory):
    directory.mkdir(parents=True, exist_ok=True)
    pilot_shots(directory)
    footsteps(directory)
    airspace(directory)
    for name, pitch, tail, grit in [
        ("vector", 188, .048, .32), ("orion", 74, .078, .46), ("sledge", 46, .14, .23),
        ("dart", 72, .092, .39), ("incoming", 138, .08, .38),
    ]:
        c = Clip(name, .18 + 4 * tail)
        c.layer(0, .011, 1.85, noise=grit)
        c.layer(.001, tail, 1., pitch, 232)
        c.layer(.003, tail * .92, 2.43, noise=grit * .38)
        c.layer(.015, tail * .46, .33, pitch * 2.36, pitch * 5)
        c.layer(.023 + tail * .3, .016, .42, noise=.69)
        c.layer(.025 + tail * .3, .012, .14, 740 + 3 * pitch)
        for delay, volume in ((.082, .88), (.157, .51)):
            c.layer(delay, tail, volume, noise=.14, attack=.006)
        c.save(directory)

    for name, pitch, length, grit in [
        ("rupture", 41, .201, .09), ("armor", 116, .064, .32),
        ("stomp", 56, .097, .12),
    ]:
        c = Clip(name, 5 * length)
        c.layer(0, length, .88, pitch, 106)
        c.layer(.002, length, 3.7, noise=grit)
        c.layer(.013, length * .77, .29, pitch * 2.42, 39)
        c.layer(length * .62, length * .35, 1.06, noise=.45)
        if name == "armor":
            c.layer(0, .056, .35, 507, 250)
        if name == "stomp":
            c.layer(.102, .032, .19, 321, 90)
        c.save(directory)

    # Short pneumatic shove for walkers and a double pressure wave with a low rolling tail.
    c = Clip("lurch", .42)
    c.layer(0, .042, .76, 110, 173)
    c.layer(0, .089, 2.8, noise=.31, attack=.008)
    c.layer(.045, .081, .35, 320, -202, attack=.026)
    c.save(directory)
    c = Clip("boom", 1.24)
    for delay, gain in [(0, 1.), (.082, .72)]:
        c.layer(delay, .023, gain * 2.2, noise=.53)
        c.layer(delay, .16, gain, 47, 127)
    c.layer(.04, .26, 3.8, noise=.088, attack=.044)
    c.layer(.08, .27, .38, 78, -33, attack=.08)
    c.save(directory)

    # Pawl strike and a rising whirr as the cable takes load.
    c = Clip("winch", .48)
    c.layer(0, .021, 1.34, noise=.61)
    c.layer(.004, .032, .57, 283, 520)
    c.layer(.016, .17, .26, 725, -526, attack=.035)
    c.layer(.025, .12, .79, noise=.17, attack=.024)
    for tooth in range(7):
        c.layer(.033 + .025 * tooth, .008, .27, noise=.51)
    c.save(directory)
    # Short ascending notes leave room for the impact and hit sound.
    c = Clip("score", .48)
    c.layer(0, .012, .26, 1660, 310)
    for delay, hz in [(.024, 659), (.080, 988), (.136, 1318)]:
        c.layer(delay, .063, .32, hz, 8, attack=.004)
        c.layer(delay, .029, .11, hz * 2.01, attack=.005)
    c.save(directory)
    c = Clip("pulse", .56)
    c.layer(0, .126, .72, 73, 945)
    c.layer(.004, .09, .42, 190, 1870)
    c.layer(0, .105, 1.78, noise=.23)
    c.save(directory)
    c = Clip("reload", .63)
    for delay, pitch in [(0, 540), (.072, 224), (.318, 147), (.402, 412)]:
        c.layer(delay, .021, .64, pitch, 370)
        c.layer(delay, .031, 1.51, noise=.56)
        c.layer(delay + .011, .016, .32, 1470)
    c.layer(.204, .061, 1.3, noise=.15, attack=.055)
    c.save(directory)
    for name, base, delay in [("confirm", 1220, .014), ("advance", 512, .088)]:
        c = Clip(name, delay * 6 + .08)
        c.layer(0, .014, .6, noise=.73)
        c.layer(0, delay, .43, base, 210)
        c.layer(delay, delay * 1.7, .36, base * 1.5)
        c.layer(delay, delay * 1.3, .16, base * 2)
        c.save(directory)


if __name__ == "__main__":
    render(Path(sys.argv[1]))
