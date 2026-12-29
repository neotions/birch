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


def mechanism(c, at, size):
    """A short metal strike with several inharmonic, rapidly damped modes."""
    c.layer(at, .004, 1.24 * size, noise=.54, attack=.00025)
    c.layer(at + .002, .013, 1.85 * size, noise=.14)
    for hz, gain in ((245, .29), (418, .19), (723, .13), (1063, .08)):
        c.layer(at, .012, gain * size, hz * c.rng.uniform(.93, 1.07))
    c.layer(at + .014, .009, .94 * size, noise=.27)


def walker_shots(directory):
    # Hz, body and reflection decay (seconds), edge bandwidth, return contact.
    # Leave the end of the firing interval open, especially on Vector.
    for name, hz, body, air, edge, reset in [
        ("vector", 101, .018, .029, .40, .033),
        ("orion", 77, .048, .085, .32, .088),
        ("sledge", 49, .105, .175, .21, .192),
        ("longbow", 62, .076, .238, .52, .308),
    ]:
        for suffix in ("", "2", "3"):
            # Six or fewer live carbine tails even at 60 rounds per second.
            c = Clip(name + suffix, .092 if name == "vector" else .18 + 4.5 * air)
            pitch = hz * c.rng.uniform(.956, 1.044)
            # Split the leading edge from the slower, turbulent pressure wave.
            c.layer(0, .005, 2.72, noise=edge, attack=.00025)
            c.layer(.003, .013, 3.62, noise=edge * .63, attack=.0004)
            c.layer(.005, body, 1.14, pitch, pitch * .92)
            c.layer(.006, body * .52, .73, pitch * 2.16, pitch * .53)
            c.layer(.004, body, 6.5, noise=.068)
            c.layer(.009, body * .67, 2.68, noise=.137)
            if name == "longbow":
                # A split crack and a distant rolling return, no sustained whistle.
                c.layer(.016, .012, 2.85, noise=.36, attack=.0004)
                c.layer(.026, .087, 4.3, noise=.052)
                c.layer(.146, .135, 2.45, noise=.075, attack=.018)
                mechanism(c, .414, .61)
            elif name == "sledge":
                c.layer(.018, .108, .82, 39, 28, attack=.006)
                c.layer(.049, .083, 4.7, noise=.06)
                mechanism(c, .268, .64)
            elif name == "orion":
                mechanism(c, .024, .76)
            else:
                c.layer(.013, .010, 1.32, noise=.26)
            for delay, gain in ((.43, 2.4), (.86, 1.7), (1.59, 1.25), (2.36, .70)):
                c.layer(delay * air * c.rng.uniform(.89, 1.11), air * .64, gain,
                        noise=.081, attack=.004)
            mechanism(c, reset * c.rng.uniform(.95, 1.05), .87)
            c.save(directory)

    # Ion Splitter Rifle: energetic plasma pulse with harmonic snap and short tail.
    for suffix in ("", "2", "3"):
        c = Clip("ion" + suffix, .22)
        pitch = 138. * c.rng.uniform(.96, 1.04)
        c.layer(0, .006, 2.05, noise=.46, attack=.00025)
        c.layer(.002, .034, 1.08, pitch, pitch * 2.4)
        c.layer(.003, .026, .62, pitch * 3.1, pitch * 1.9)
        c.layer(.004, .038, 2.85, noise=.09)
        mechanism(c, .048 * c.rng.uniform(.95, 1.05), .55)
        c.save(directory)

    # Ion Laser Core sustained beam pulse: layered harmonic plasma roar.
    c = Clip("laser-core", .24)
    c.layer(0, .14, .78, 92, 28, attack=.010)
    c.layer(.004, .13, .46, 276, 44, attack=.012)
    c.layer(.008, .12, .28, 554, -40, attack=.014)
    c.layer(0, .15, 1.65, noise=.14, attack=.012)
    c.save(directory)

    # The mount is audible only from inside. The delayed contact accompanies
    # the moving carriage, independent of the external report.
    for name, decay, seat in [("cab", .036, .055), ("cabHeavy", .105, .15)]:
        c = Clip(name, .19 if name == "cab" else .15 + 4 * decay)
        c.layer(.009, decay, 1.14, 79, 39, attack=.005)
        c.layer(.013, decay, 4.8, noise=.053)
        c.layer(.022, decay * .54, .58, 157, 28)
        mechanism(c, seat, .94)
        c.save(directory)

    for name, steel in [("chip", False), ("strike", True)]:
        c = Clip(name, .25)
        c.layer(0, .012, 2.24, noise=.37)
        c.layer(.003, .034, 3.57, noise=.094)
        if steel:
            mechanism(c, .007, 1.2)
            for hz in (363, 554, 929):
                c.layer(.008, .047, .22, hz, 24)
        else:
            for at in (.026, .042, .067, .105, .153):
                c.layer(at, .008, .65, noise=c.rng.uniform(.15, .34))
        c.save(directory)


def rail_dmr(directory):
    # Instant electrical snap and a heavy low pulse. Leave the last part of the
    # 300 ms cycle clear for a rising capacitor tone and a short seating click.
    c = Clip("dmr", .48)
    c.layer(0, .009, 3.1, noise=.84, attack=.00015)
    c.layer(.002, .018, 1.26, 570, 3400, attack=.0003)
    c.layer(.004, .057, 1.65, 65, 158, attack=.0006)
    c.layer(.005, .036, .95, 137, 325)
    c.layer(.006, .045, 3.8, noise=.12)
    c.layer(.011, .051, .46, 369, 870)
    c.layer(.014, .072, .26, 746, 1350)
    c.layer(.031, .081, 2.0, noise=.055, attack=.009)
    c.layer(.074, .058, 1.28, noise=.21, attack=.005)
    c.layer(.139, .102, .135, 1080, -770, attack=.059)
    c.layer(.176, .072, .085, 1620, -650, attack=.043)
    mechanism(c, .256, .53)
    c.layer(.261, .012, .16, 1350, 170)
    c.save(directory)


def pilot_shots(directory):
    rail_dmr(directory)
    # M6: a short pressure crack over a low thump, followed by the two
    # contacts of the cylinder turning and locking at tick 13 of 22.
    for suffix, pitch in (("", 69.), ("-2", 73.), ("-3", 66.)):
        c = Clip("magnum" + suffix, .46)
        c.layer(0, .010, 3.4, noise=.89, attack=.00015)
        c.layer(.002, .013, 1.2, 410, 2200, attack=.0003)
        c.layer(.003, .060, 1.8, pitch, 184, attack=.0005)
        c.layer(.005, .042, 1.06, pitch * 2.1, 340)
        c.layer(.006, .039, 4.2, noise=.15)
        c.layer(.013, .038, .37, pitch * 5.6, 490)
        c.layer(.029, .083, 2.4, noise=.064, attack=.008)
        c.layer(.067, .045, 1.18, noise=.21, attack=.004)
        mechanism(c, .145, .36)
        mechanism(c, 13 / 60, .64)
        c.layer(.219, .021, .19, pitch * 16, 120)
        c.save(directory)

    # Short, bright attacks survive the mixer's ~3 ms voice fade-in. Keep the
    # low punch separate from the much longer, scattered outdoor reflections.
    for name, hz, body, air, edge, return_at in [
        ("heavy-ar", 63, .058, .104, .38, .063),
        ("ar", 88, .037, .081, .49, .043),
        ("smg", 121, .021, .044, .58, .029),
        ("sniper", 58, .068, .228, .47, .128),
        ("lmg", 66, .048, .110, .35, .054),
        ("rocket", 46, .092, .171, .21, .090),
        ("sparrow", 82, .041, .136, .16, .112),
        ("pistol", 142, .022, .052, .62, .036),
    ]:
        # Change the texture and timing across a burst without spending extra
        # mixer voices or replaying a single identical sample at high cadence.
        variants = ("", "2", "3") if name in ("ar", "smg", "lmg", "sniper", "heavy-ar", "pistol") else ("",)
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
            if name in ("rocket", "sparrow"):
                c.layer(at, .009, .86, noise=.62, attack=.0003)
                c.layer(at + .002, .008, .21, 930 + pitch * 4)
                c.layer(at + .011, .006, .58, noise=.37)
            else:
                mechanism(c, at, .72)
                c.layer(.008, body * .68, 2.35, noise=.14)
                if name == "sniper":
                    c.layer(.016, .012, 2.38, noise=.27)
                    c.layer(.094, .152, 2.1, noise=.065, attack=.012)
                    mechanism(c, .284, .51)
            # A compact pressure pulse just behind the crack keeps the report
            # audible on small speakers. Leave space for the breech to return.
            if name not in ("rocket", "sparrow"):
                c.layer(.002, .005, 2.65, noise=.83, attack=.00015)
                c.layer(.005, body * .55, 1.05, pitch * 1.48, 213, attack=.0015)
                c.layer(.008, body * .38, .61, pitch * 3.19, 109)
                if name == "smg":
                    c.layer(.010, .006, 1.94, noise=.59)
                    c.layer(.022, .006, .37, 464, 220)
                elif name == "ar":
                    c.layer(.014, .011, 1.90, noise=.32)
                    mechanism(c, .065, .62)
                elif name == "heavy-ar":
                    c.layer(.014, .046, 1.35, 52, 145)
                    c.layer(.019, .023, 1.94, noise=.27)
                    mechanism(c, .098, 1.18)
                elif name == "lmg":
                    c.layer(.014, .037, 1.04, 53, 72)
                    mechanism(c, .079, 1.16)
                elif name == "pistol":
                    c.layer(.008, .006, 2.05, noise=.64)
                    c.layer(.018, .009, .46, 540, 260)
                    mechanism(c, .042, .52)
                else:
                    c.layer(.011, .071, 1.05, 44, 95)
                    c.layer(.045, .042, 2.2, noise=.19, attack=.003)
            c.layer(.018, air, 2.7, noise=.035, attack=.014)
            for delay, gain in ((.033, 1.15), (.078, .82), (.141, .53)):
                c.layer(delay * c.rng.uniform(.9, 1.1), air * .64, gain,
                        noise=edge * .22, attack=.003)
            if name in ("ar", "smg", "lmg"):
                # Duck the reflection before the following round of a burst.
                for i in range(len(c.frames)):
                    c.frames[i] *= .48 + .52 * math.exp(-max(0., i / RATE - at) / body)
            c.save(directory)

    # Model 2097. Two sharp contacts mark the ends of the 48-tick pump stroke.
    for suffix in ("", "-2", "-3"):
        c = Clip("model2097" + suffix, .79)
        pitch = c.rng.uniform(64, 72)
        c.layer(0, .006, 3.4, noise=.85, attack=.0002)
        c.layer(.002, .024, 4.8, noise=.38, attack=.0005)
        c.layer(.005, .068, 1.65, pitch, 173)
        c.layer(.009, .052, 5.2, noise=.087)
        c.layer(.024, .087, .57, pitch * .67, 46)
        c.layer(.066, .095, 2.2, noise=.075, attack=.012)
        for start, stop, weight in ((.17, .35, 1.05), (.43, .62, 1.37)):
            c.layer(start, .094, 1.05, noise=.28, attack=.06)
            for i in range(6):
                c.layer(start + i * .026, .012, .49, noise=.47)
            mechanism(c, stop, weight)
            c.layer(stop + .012, .022, .24 * weight, 1280, 180)
        c.save(directory)

    # XM64: a hollow pop, then a dry double clack in the gap before the next shot.
    for suffix in ("", "-2", "-3"):
        c = Clip("xm64" + suffix, .24)
        pitch = c.rng.uniform(96, 105)
        c.layer(0, .005, 2.55, noise=.73, attack=.0002)
        c.layer(.002, .012, 3.2, noise=.29, attack=.0004)
        c.layer(.003, .025, 1.85, pitch, 184)
        c.layer(.004, .014, .82, pitch * 2.8, 115)
        c.layer(.007, .019, 3.7, noise=.085)
        at = c.rng.uniform(.027, .032)
        mechanism(c, at, .84)
        c.layer(at + .014, .005, .94, noise=.48, attack=.0002)
        c.layer(at + .014, .006, .35, pitch * 6.2, 84)
        c.layer(.046, .042, 1.1, noise=.047, attack=.009)
        c.save(directory)

    # F-303B (3-round burst railgun): razor-sharp supersonic rail crack + harmonic ping
    # that stays clean at 900 RPM (67 ms spacing) and settles cleanly in the burst pause.
    for suffix, pitch in (("", 94.), ("-2", 99.), ("-3", 91.)):
        c = Clip("f303b" + suffix, .22)
        c.layer(0, .006, 2.85, noise=.86, attack=.00015)
        c.layer(.001, .013, 1.18, 660, 2950, attack=.00025)
        c.layer(.003, .034, 1.52, pitch, 195, attack=.0005)
        c.layer(.004, .024, .86, pitch * 2.35, 340)
        c.layer(.005, .029, 3.4, noise=.14)
        c.layer(.008, .028, .44, 445, 890)
        c.layer(.011, .036, .24, 920, 1280)
        at = c.rng.uniform(.034, .040)
        mechanism(c, at, .64)
        c.layer(at + .005, .011, .18, 1460, 190)
        c.layer(.024, .044, 1.35, noise=.06, attack=.006)
        for i in range(len(c.frames)):
            c.frames[i] *= .44 + .56 * math.exp(-max(0., i / RATE - .042) / .028)
        c.save(directory)

    # Light AR: a pressure pulse excites a few damped coil resonances.
    # Filter noise through the coils so the tail has texture without a fixed buzz.
    for suffix in ("", "2", "3"):
        c = Clip("light-ar" + suffix, .155)
        pitch = c.rng.uniform(.96, 1.04)
        c.layer(0, .004, 1.55, noise=.48, attack=.00025)
        c.layer(.001, .012, 2.6, noise=.18, attack=.0005)
        c.layer(.001, .021, 1.28, 107 * pitch, 125, attack=.0008)
        c.layer(.003, .021, 3.2, noise=.075)
        c.layer(.002, .016, .72, 345 * pitch, 235, attack=.0015)
        c.layer(.006, .023, .43, 521 * pitch, 160, attack=.002)
        c.layer(.003, .019, .36, 746 * pitch, 328, attack=.001)
        c.layer(.009, .028, .26, 672 * pitch, -142, attack=.005)
        for hz, bandwidth, gain in ((385, 46, .62), (815, 92, .48), (1530, 180, .21)):
            decay = math.exp(-math.pi * bandwidth / RATE)
            angle = math.tau * hz * pitch / RATE
            pole = decay * complex(math.cos(angle), math.sin(angle))
            drive = gain * math.sqrt(6 * (1 - decay * decay))
            mode = 0j
            for i in range(len(c.frames)):
                t = i / RATE
                mode = pole * mode + drive * c.rng.uniform(-1, 1)
                c.frames[i] += mode.imag * min(1., t / .004) * math.exp(-t / .032)
        c.layer(.024, .032, 1.55, noise=.044, attack=.007)
        c.save(directory)

    # Overlap short, rising sweeps so a cancelled charge dies away quickly.
    for name, pitch in (("capacitor", 260), ("capacitor2", 460), ("capacitor3", 760)):
        c = Clip(name, .132)
        c.layer(0, .126, .69, pitch, -pitch * .38, attack=.013)
        c.layer(.004, .089, .48, pitch * 2.01, -pitch * .69, attack=.018)
        c.layer(.002, .029, .9, noise=.18)
        c.layer(.049, .035, .24, pitch * 3, -pitch, attack=.009)
        c.save(directory)

    c = Clip("discharge", .74)
    c.layer(.001, .016, 2.98, noise=.61, attack=.0003)
    c.layer(.004, .078, 1.53, 58, 392)
    c.layer(.008, .132, .64, 117, 46)
    c.layer(.031, .071, 2.82, noise=.08)
    c.layer(.122, .099, .55, 66, 173, attack=.010)
    c.layer(.004, .057, 1.23, 235, 1870)
    c.layer(.008, .091, .76, 463, 2310)
    c.layer(.015, .098, 1.94, noise=.175)
    c.layer(.072, .15, 1.98, noise=.044, attack=.025)
    c.layer(.118, .117, .32, 275, 580, attack=.007)
    mechanism(c, .233, .82)
    c.save(directory)

    # Separate the pilot's confirmed contact from the muzzle transient. A
    # finishing hit releases a second, descending metallic snap in the gap.
    for name, finish in (("pilot-hit", False), ("pilot-kill", True)):
        c = Clip(name, .18 if finish else .081)
        c.layer(.001, .004, 1.67, noise=.77, attack=.00015)
        c.layer(.003, .010, .51, 358, 257)
        c.layer(.015, .006, 1.80, noise=.54, attack=.0002)
        c.layer(.016, .011, .42, 1350, 113)
        c.layer(.017, .014, .38, 233, 89)
        if finish:
            c.layer(.035, .020, 1.45, noise=.31, attack=.0004)
            c.layer(.037, .033, .66, 116, 176)
            c.layer(.040, .022, .45, 880, 430)
            c.layer(.061, .029, .32, 659, 44)
        c.save(directory)

    headshot(directory)


def headshot(directory):
    c = Clip("pilot-headshot", .165)

    # A single pressure front and its recoil, with no sustained oscillator.
    def impact(at, width, strength):
        center = round(at * RATE)
        radius = math.ceil(4 * width * RATE)
        for i in range(max(0, center - radius), min(len(c.frames), center + radius)):
            x = (i - center) / (width * RATE)
            c.frames[i] += strength * (1 - x * x) * math.exp(-.5 * x * x)

    impact(.0006, .00014, 1.7)
    impact(.003, .00061, -1.18)
    impact(.009, .00225, 1.65)
    impact(.032, .0029, -1.32)
    impact(.048, .0018, .94)
    c.layer(0, .0042, 2.25, noise=.88, attack=.00008)
    c.layer(.001, .016, 2.6, noise=.19, attack=.0004)
    c.layer(.007, .031, 3.4, noise=.046, attack=.001)
    c.layer(.029, .018, 2.35, noise=.31, attack=.00018)
    c.layer(.042, .027, 2.15, noise=.09, attack=.002)

    # Uneven fractures arrive in two clusters. The last fragments lose their edge.
    for onset, spread, count, gain in ((.002, .011, 14, 1.), (.028, .052, 26, 1.24)):
        for _ in range(count):
            t = c.rng.random() ** 2
            at = onset + t * spread
            weight = gain * (1 - .78 * t) * c.rng.uniform(.36, 1.)
            impact(at, c.rng.uniform(.00006, .00042), c.rng.choice((-1, 1)) * weight)
            c.layer(at, c.rng.uniform(.0006, .0038), weight * 1.6,
                    noise=c.rng.uniform(.32, .92), attack=.00006)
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


def titan_effects(directory):
    # Dry, irregular GM tube clicks. The mixer schedules these by exposure.
    c = Clip("geiger", .041)
    c.layer(.0004, .002, 1.9, noise=.90, attack=.00012)
    c.layer(.0007, .003, .35, 2630, 940, attack=.0001)
    c.layer(.003, .004, .62, noise=.41, attack=.00015)
    c.save(directory)

    # Two beating siren harmonics give way to a short, lower echo.
    c = Clip("siren", .96)
    for hz in (546, 552, 816):
        c.layer(0, .38, .55, hz, -275, attack=.084)
        c.layer(.32, .23, .35, hz * .71, 162, attack=.065)
    c.save(directory)

    c = Clip("emp", .83)
    c.layer(0, .024, 1.84, noise=.87, attack=.0003)
    c.layer(.005, .19, .8, 51, 274)
    c.layer(.012, .24, .4, 237, 1670)
    for _ in range(18):
        c.layer(c.rng.uniform(.01, .41), .011, .58, noise=.59, attack=.0003)
    c.save(directory)

    c = Clip("mortar", .48)
    c.layer(0, .44, .65, 342, 1310, attack=.23)
    c.layer(.004, .42, .34, 338, 1440, attack=.25)
    c.layer(.18, .24, 2.45, noise=.06, attack=.17)
    c.save(directory)

    c = Clip("napalm", .64)
    c.layer(0, .19, 4.8, noise=.082, attack=.024)
    c.layer(.03, .14, .84, 45, 91)
    for _ in range(25):
        c.layer(c.rng.uniform(.076, .54), .009, .5, noise=.62)
    c.save(directory)


def render(directory):
    directory.mkdir(parents=True, exist_ok=True)
    walker_shots(directory)
    pilot_shots(directory)
    footsteps(directory)
    airspace(directory)
    titan_effects(directory)
    for name, pitch, tail, grit in [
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
    # A short electrical crack, falling carrier and scattered glassy partials.
    c = Clip("shield-break", .58)
    c.layer(0, .023, 1.3, noise=.81)
    c.layer(.002, .145, .56, 94, 1180)
    c.layer(.014, .062, .96, noise=.18)
    for i, frequency in enumerate((2790, 1840, 1270, 905, 610)):
        start = .008 + i * .022
        c.layer(start, .047 + .009 * i, .27, frequency, 86, attack=.002)
        c.layer(start, .011, .38, noise=.69)
    c.save(directory)
    # Rising twin turbine harmonics, with a short rush of air before the first shot.
    c = Clip("dive", 2.)
    for i in range(len(c.frames)):
        t = i / RATE
        phase = math.tau * (285 * t + 75 * t * t + 22 * t ** 3)
        gain = min(1., t * 12) * (.15 + .13 * t) * min(1., (2 - t) * 6)
        c.frames[i] = gain * (math.sin(phase) + .44 * math.sin(phase * 2.013))
    c.layer(1.12, .44, 1.5, noise=.14, attack=.38)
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
    # Brief dry double contact. Avoid a repeating pitched note in automatic fire.
    c = Clip("confirm", .084)
    c.layer(0, .006, 1.42, noise=.57, attack=.0003)
    c.layer(.002, .009, .38, 696, 86)
    c.layer(.012, .008, 1.41, noise=.28, attack=.0003)
    c.layer(.012, .010, .31, 1045, 92)
    c.save(directory)
    base, delay = 512, .088
    c = Clip("advance", delay * 6 + .08)
    c.layer(0, .014, .6, noise=.73)
    c.layer(0, delay, .43, base, 210)
    c.layer(delay, delay * 1.7, .36, base * 1.5)
    c.layer(delay, delay * 1.3, .16, base * 2)
    c.save(directory)


if __name__ == "__main__":
    render(Path(sys.argv[1]))
