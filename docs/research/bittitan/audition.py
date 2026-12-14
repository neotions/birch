"""Offline BitTitan listening study. Run from the checkout root after compiling mix.cpp."""
import hashlib
import io
from pathlib import Path
import subprocess
import sys
import zipfile

import numpy as np
import pyloudnorm as pyln
from scipy import signal
import soundfile as sf

RATE = 48000
DEST = Path("artifacts/bittitan-feel")
PACK = "029d734af1582474edf3a694d1b0cebc97c1c152f2f39fa34d4c2bafc5de77f8"


def layer(pack, name, take, speed, low, high, decay_ms, start_ms=0):
    data = pack.read(f"Audio/impact{name}_{take:03}.ogg")
    samples, rate = sf.read(io.BytesIO(data), always_2d=True)
    samples = samples.mean(axis=1)
    samples = samples[np.argmax(abs(samples) > .02):]
    t = np.arange(RATE // 4) / RATE - start_ms / 1000
    x = np.interp(t * rate * speed, np.arange(len(samples)), samples, left=0, right=0)
    band = signal.butter(2, [low, high], fs=RATE, btype="bandpass", output="sos")
    x = signal.sosfilt(band, x) * np.exp(-np.maximum(t, 0) * 1000 / decay_ms)
    return x / np.linalg.norm(x)


def write(name, samples):
    x = np.tanh(samples) * .94
    x[-480:] *= np.linspace(1, 0, 480)
    sf.write(DEST / name, x, RATE, subtype="PCM_16")


def design(pack):
    for i in range(3):
        # Strike, weight, splinter and a quieter return. Preserve the same pulse across takes.
        snap = layer(pack, "Plate_heavy", i, 1.19, 450, 9200, 15, 1.7)
        body = layer(pack, "Wood_medium", 0, .79, 65, 560, 42, 1)
        crunch = layer(pack, "Punch_heavy", i, 1.37, 160, 4800, 33)
        clack = layer(pack, "Metal_medium", i, 1.32, 970, 7900, 10, 31 + i)
        tail = layer(pack, "Metal_heavy", i, .68, 240, 3100, 60, 20)
        # A short diffuse reflection of the strike fills out the dry impacts.
        t = np.arange(len(snap)) / RATE
        impulse = np.random.default_rng(123 + i).normal(size=len(t))
        impulse *= (t > .006) * np.exp(-t / .038)
        room = signal.fftconvolve(snap + crunch, impulse)[:len(t)]
        room /= np.linalg.norm(room)
        write(f"take{i+1}.wav", 14*snap + 12*body + 11*crunch + 3*clack + 5*tail + 8*room)
    tick = layer(pack, "Metal_light", 0, 1.26, 2400, 10000, 6, 10)
    chip = layer(pack, "Glass_light", 0, 1.54, 1300, 7800, 9, 18)
    write("click.wav", (4*tick + 3*chip)[:3360])


def compare():
    meter = pyln.Meter(RATE)
    reel = []
    for label in "ABCD":
        x = np.fromfile(DEST / f"{label}.f32", dtype="<f4").reshape(-1, 2).astype(float)
        if len(x) != 168000 or not np.allclose(x[:, 0], x[:, 1]):
            raise ValueError("unexpected length or panning")
        loudness = meter.integrated_loudness(x)
        x *= 10 ** ((-20 - loudness) / 20)
        if not np.isfinite(x).all() or abs(x).max() >= 1:
            raise ValueError("bad output level")
        start = RATE // 5
        miss = x[start:start+12000, 0]
        hit = x[4*start:4*start+12000, 0]
        cue = hit - miss
        onset = np.flatnonzero(abs(cue) > .0001)
        if not len(onset) or (onset[0] >= 480) != (label in "CD"):
            raise ValueError("missing or unexpected hit cue")
        energy = miss ** 2
        early = energy[:480].sum() / energy.sum()
        hz, power = signal.periodogram(miss, RATE)
        bass = power[hz < 500].sum() / power.sum()
        print(f"{label} raw {loudness:.2f} LUFS, matched peak {abs(x).max():.3f}, "
              f"first 10 ms {early:.1%}, under 500 Hz {bass:.1%}, "
              f"hit onset {onset[0] / 48:.2f} ms")
        reel.append(x)
    path = DEST / "BitTitan-ABCD.wav"
    sf.write(path, np.concatenate(reel), RATE, subtype="PCM_16")
    decoded, rate = sf.read(path)
    for part in np.split(decoded, 4):
        if rate != RATE or abs(meter.integrated_loudness(part) + 20) > .01:
            raise ValueError("loudness check failed")


if __name__ == "__main__":
    archive = DEST / "impact.zip"
    if hashlib.sha256(archive.read_bytes()).hexdigest() != PACK:
        raise ValueError("expected Kenney Impact Sounds 1.0")
    subprocess.run([sys.executable, "games/bittitan/audio.py", DEST], check=True)
    with zipfile.ZipFile(archive) as source:
        design(source)
    subprocess.run([Path("build/windows-release/Release/feel-study.exe").resolve()],
                   cwd=DEST, check=True)
    compare()
