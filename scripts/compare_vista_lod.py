#!/usr/bin/env python3
"""Capture matched Birch LOD variants and summarize their native frame traces."""
import argparse
import csv
import json
import math
import re
from pathlib import Path
import statistics
import subprocess

from devtools import native_environment

VARIANTS = ("alpha", "fine", "stepped")


def nearest_rank(values: list[float], q: float) -> float:
    return values[math.ceil(q * len(values)) - 1]


def summarize(trace: Path) -> dict:
    with trace.open(newline="", encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    ready = [row for row in rows if row["ready"] == "1"]
    # Frame intervals are CPU-side trace samples, not display presentation times.
    samples = sorted(float(row["frame_ms"]) for row in ready[1:])
    summary = {
        "frames": len(rows),
        "ready_frames": len(ready),
        "collision_stalls": max((int(row["collision_stalls"]) for row in rows), default=0),
    }
    if samples:
        summary["ready_frame_interval_ms"] = {
            "median": statistics.median(samples),
            "p95": nearest_rank(samples, 0.95),
            "p99": nearest_rank(samples, 0.99),
            "worst": samples[-1],
        }
    return summary


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path, help="world_playtest binary from the combined build")
    parser.add_argument("output", type=Path, help="new directory for BMP, CSV, and log files")
    parser.add_argument("--mountain", action="store_true", help="use Mountain Vista's spawn camera")
    parser.add_argument("--distance", type=int, help="metres; defaults to 450 or 600 for Mountain Vista")
    parser.add_argument("--frames", type=int, default=120)
    parser.add_argument("--repeats", type=int, default=1)
    parser.add_argument("--software", action="store_true")
    parser.add_argument("--offscreen", action="store_true")
    args = parser.parse_args()
    if args.frames < 1 or args.repeats < 1:
        parser.error("frames and repeats must be positive")
    distance = args.distance if args.distance is not None else (600 if args.mountain else 450)
    if not 24 <= distance <= 2048:
        parser.error("distance must be between 24 and 2048 metres")
    binary = args.binary.resolve(strict=True)
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    env = native_environment(software=args.software, offscreen=args.offscreen)
    camera = ["--mountain-vista"] if args.mountain else ["--peaceful", "--ridge-view"]
    results = []
    for repeat in range(args.repeats):
        variants = VARIANTS if repeat % 2 == 0 else tuple(reversed(VARIANTS))
        for variant in variants:
            name = f"{repeat + 1:02d}-{variant}"
            capture = output / f"{name}.bmp"
            trace = output / f"{name}.csv"
            log = output / f"{name}.log"
            command = [
                str(binary), *camera, "--frames", str(args.frames), "--view-distance", str(distance),
                "--distant-lod", variant, "--capture", str(capture), "--trace", str(trace),
            ]
            with log.open("w", encoding="utf-8") as stream:
                subprocess.run(command, env=env, stdout=stream, stderr=subprocess.STDOUT,
                               check=True, timeout=180)
            if not capture.is_file() or capture.stat().st_size <= 54:
                raise RuntimeError(f"Missing or empty capture; see {log}")
            counters = {}
            for key, value in re.findall(r"\b(distant_\w+|max_distant_ms)=([0-9.]+)",
                                         log.read_text(encoding="utf-8", errors="replace")):
                counters[key] = float(value) if "." in value else int(value)
            results.append({
                "variant": variant, "run": repeat + 1, "distance_m": distance,
                **summarize(trace), "distant_counters": counters,
            })
    (output / "summary.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    print(output / "summary.json")


if __name__ == "__main__":
    main()
