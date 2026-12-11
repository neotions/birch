"""Record clean gameplay with BitTitan's windowless GPU path and native mixer."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("ffmpeg", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--gauntlet", action="store_true")
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="bittitan-", dir=args.output.parent) as directory:
        take = Path(directory)
        subprocess.run([args.game.resolve(), "--record-gauntlet" if args.gauntlet else "--record", take], check=True)
        subprocess.run([
            args.ffmpeg.resolve(), "-hide_banner", "-loglevel", "error", "-y",
            "-framerate", "30", "-i", take / "frame-%05d.bmp",
            "-f", "f32le", "-ar", "48000", "-ac", "2", "-i", take / "audio.f32",
            "-c:v", "libx264", "-crf", "17", "-preset", "fast", "-pix_fmt", "yuv420p",
            "-c:a", "aac", "-b:a", "160k", "-movflags", "+faststart", args.output,
        ], check=True)


if __name__ == "__main__":
    main()
