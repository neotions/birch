"""Render a local, loudness-matched BitTitan comparison from Release assets."""

import argparse
from array import array
import math
from pathlib import Path
import re
import subprocess
import sys
import wave


ROOT = Path(__file__).resolve().parents[3]
RATE = 48000


def clip(assets, name, count, offset=0):
    with wave.open(str(assets / f"{name}.wav"), "rb") as source:
        if (source.getframerate(), source.getsampwidth(), source.getnchannels()) != (RATE, 2, 1):
            raise ValueError(f"Unexpected format for {name}")
        source.setpos(offset)
        frames = array("h", source.readframes(count))
    if len(frames) != count:
        raise ValueError(f"Short clip {name}")
    if sys.byteorder != "little":
        frames.byteswap()
    return frames


def save_clip(out, name, frames):
    samples = array("h", (round(max(-32767, min(32767, value))) for value in frames))
    if sys.byteorder != "little":
        samples.byteswap()
    with wave.open(str(out / f"{name}.wav"), "wb") as sink:
        sink.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        sink.writeframes(samples.tobytes())


def design(assets, out):
    # Accent the current shot with a short layered boot thump and mechanical return.
    boot = clip(assets, "boot", 4800)
    reload = clip(assets, "reload", 4800)
    strike = ((.70 * a + .56 * b) * math.exp(-i / 1200) for i, (a, b) in enumerate(zip(boot, reload)))
    save_clip(out, "strike", strike)

    # Clip the short front edge of two authored mechanical cues, suppress the
    # low resonator, and leave a 6 ms gap around the simultaneous gun attack.
    short = clip(assets, "reload", 1920)
    high = clip(assets, "confirm", 1920)
    click = [0] * 288
    low = 0.0
    for i, (a, b) in enumerate(zip(short, high)):
        mixed = .70 * a + .66 * b
        low += .21 * (mixed - low)
        click.append(3.0 * (mixed - low) * math.exp(-i / 420) * max(0.0, 1.0 - i / 1920))
    save_clip(out, "click", click)


def ffmpeg(tool, options):
    return subprocess.run([tool, "-hide_banner", "-nostdin", *options], check=True,
                          stderr=subprocess.PIPE, text=True).stderr


def loudness(tool, options):
    log = ffmpeg(tool, [*options, "-af", "ebur128", "-f", "null", "-"])
    match = re.findall(r"Integrated loudness:\s+I:\s+(-?[\d.]+) LUFS", log)
    if not match:
        raise ValueError("ffmpeg did not measure integrated loudness")
    return float(match[-1])


def compare(tool, out):
    raw = ["-f", "f32le", "-ar", str(RATE), "-ac", "2", "-i"]
    for scene in ("quiet", "busy"):
        observations = []
        target = -23.0
        for variant in "ABCD":
            take = out / f"{variant}-{scene}"
            pcm = take.with_suffix(".f32")
            data = array("f")
            data.frombytes(pcm.read_bytes())
            if sys.byteorder != "little":
                data.byteswap()
            if len(data) != 2 * RATE * 1590 // 60 or not all(map(math.isfinite, data)):
                raise ValueError(f"Invalid PCM for {take.name}")
            peak = max(map(abs, data))
            if not 0 < peak < 1:
                raise ValueError(f"Silent or clipped take {take.name}")
            measured = loudness(tool, [*raw, str(pcm)])
            target = min(target, measured + 20 * math.log10(.90 / peak))
            observations.append((take, measured, peak))
        for take, measured, peak in observations:
            gain = target - measured
            wav = take.with_suffix(".wav")
            ffmpeg(tool, ["-y", *raw, str(take.with_suffix(".f32")), "-af", f"volume={gain:.4f}dB",
                          "-c:a", "pcm_s16le", str(wav)])
            matched = loudness(tool, ["-i", str(wav)])
            if abs(matched - target) > .15:
                raise ValueError(f"Loudness mismatch for {take.name}: {matched:.1f}")
            print(f"{take.name}: {measured:.1f} to {matched:.1f} LUFS, matched peak {peak * 10 ** (gain / 20):.3f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "artifacts/birch070/bittitan-audio")
    parser.add_argument("--ffmpeg", type=Path, default=ROOT / ".tools/video-0.5.2/ffmpeg.exe")
    args = parser.parse_args()
    release = ROOT / "build/windows-release/Release"
    assets = release / "bittitan-foundry-assets"
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    design(assets, out)
    subprocess.run([release / "bittitan_audio_study.exe", assets, out], check=True)
    compare(args.ffmpeg.resolve(), out)
