"""Summarize a Mountain Vista playtest trace without mixing startup and travel."""

import argparse
import csv
import json
import math
from pathlib import Path


def profile(rows):
    if len(rows) < 2:
        return {"frames": len(rows)}
    # elapsed_ms is wall clock; frame_ms is the engine's own reported timing.
    # Keep both: a bounded timestep is not proof that presentation stayed smooth.
    wall = sorted(float(b["elapsed_ms"]) - float(a["elapsed_ms"])
                  for a, b in zip(rows, rows[1:]))
    frame = sorted(float(row["frame_ms"]) for row in rows)

    def percentile(samples, fraction):
        return round(samples[math.ceil(len(samples) * fraction) - 1], 3)

    return {
        "frames": len(rows),
        "wall_interval_p50_ms": percentile(wall, .50),
        "wall_interval_p95_ms": percentile(wall, .95),
        "wall_interval_p99_ms": percentile(wall, .99),
        "reported_frame_p95_ms": percentile(frame, .95),
        "peak_terrain_cpu_bytes": max(int(row["cpu_bytes"]) for row in rows),
        "peak_terrain_gpu_bytes": max(int(row["gpu_bytes"]) for row in rows),
        "peak_pending_bytes": max(int(row["pending_bytes"]) for row in rows),
        "peak_resident_columns": max(int(row["columns"]) for row in rows),
        "loaded_columns_delta": int(rows[-1]["loaded_columns"]) - int(rows[0]["loaded_columns"]),
        "collision_stalls_delta": int(rows[-1]["collision_stalls"]) - int(rows[0]["collision_stalls"]),
    }


# These timings overlap: fence wait is part of upload, and swap wait/submit
# are part of draw. Worker totals can advance by more than one frame's time.
STAGES = ("frame_work_ms", "terrain_pump_ms", "distant_lod_ms",
          "terrain_upload_ms", "terrain_fence_wait_ms", "draw_ms",
          "swapchain_wait_ms", "frame_fence_wait_ms", "submit_ms",
          "previous_trace_write_ms")
WORKER_TOTALS = ("worker_sample_total_ms", "worker_mesh_total_ms", "worker_pack_total_ms")
PHASES = ("events_ms", "first_pump_ms", "setup_ms", "simulation_ms", "audio_ms",
          "bookkeeping_ms", "scene_ms", "entities_ms", "distant_lod_ms", "hover_ms",
          "hud_ms", "draw_ms", "tail_ms")
SOURCE_COUNTERS = ("worker_pin_total_ms", "worker_read_total_ms", "worker_decode_total_ms",
                   "worker_pack_bytes_total", "worker_cache_hits_total",
                   "worker_cache_misses_total", "worker_accepted_total")


def full_frame_profile(rows):
    if len(rows) < 2 or not all(k in rows[0] for k in PHASES + SOURCE_COUNTERS):
        return None
    intervals = []
    phase_residual = []
    for old, row in zip(rows, rows[1:]):
        f = lambda k: float(row[k])
        wall = f("elapsed_ms") - float(old["elapsed_ms"])
        scopes = {k: f(k) for k in PHASES}
        phase_residual.append(abs(f("frame_work_ms") - sum(scopes.values())))
        kernel = int(row["main_thread_cpu_100ns_total"]) - int(old["main_thread_cpu_100ns_total"])
        cycles = int(row["main_thread_cycles_total"]) - int(old["main_thread_cycles_total"])
        intervals.append({
            "frame": int(row["frame"]), "time_ms": f("elapsed_ms"), "wall_ms": round(wall, 3),
            "main_thread_cpu_ms": round(kernel / 10000, 3) if int(row["qpc"]) else None,
            "main_thread_cycles": cycles if int(row["qpc"]) else None,
            "previous_trace_io_ms": f("previous_trace_write_ms"),
            "previous_pace_ms": f("previous_pace_ms"),
            "between_frames_ms": round(wall - f("frame_work_ms") - f("previous_trace_write_ms")
                                       - f("previous_pace_ms"), 3),
            "largest_phase": max(scopes, key=scopes.get), "phases_ms": scopes,
            "mount_step_ms": f("mount_step_ms"), "world_tick_ms": f("world_tick_ms"),
            "map_ms": f("map_ms"), "swapchain_wait_ms": f("swapchain_wait_ms"),
            "terrain_fence_wait_ms": f("terrain_fence_wait_ms"),
            "mount": bool(int(row["mounted"])), "focused": bool(int(row["focused"])),
            "paused": bool(int(row["paused"])), "ticks": int(row["ticks_this_frame"]),
        })
    return {
        "max_phase_accounting_error_ms": round(max(phase_residual), 4),
        "phase_p95_ms": {k: sorted(float(r[k]) for r in rows)[math.ceil(len(rows)*.95)-1]
                         for k in PHASES},
        "worker_source_delta": {key: round(float(rows[-1][key]) - float(rows[0][key]), 3)
                                for key in SOURCE_COUNTERS},
        "worst_intervals": sorted(intervals, key=lambda r: r["wall_ms"], reverse=True)[:8],
    }


def stage_profile(rows):
    if len(rows) < 2 or not all(key in rows[0] for key in STAGES + WORKER_TOTALS):
        return None
    stage_stats = {}
    for key in STAGES:
        values = sorted(float(row[key]) for row in rows)
        stage_stats[key] = {"p95": values[math.ceil(len(values) * .95) - 1],
                            "max": values[-1]}
    gaps = sorted(((float(b["elapsed_ms"]) - float(a["elapsed_ms"]), b)
                   for a, b in zip(rows, rows[1:])), key=lambda x: x[0], reverse=True)
    return {
        "stage_ms": stage_stats,
        "worker_delta_ms": {key: round(float(rows[-1][key]) - float(rows[0][key]), 3)
                            for key in WORKER_TOTALS},
        "gaps_over_100ms": sum(dt > 100 for dt, _ in gaps),
        "worst_intervals": [
            {"frame": int(row["frame"]), "elapsed_ms": float(row["elapsed_ms"]),
             "wall_interval_ms": round(dt, 3), "pending_jobs": int(row["pending_jobs"]),
             "terrain_upload_bytes": int(row["terrain_upload_bytes"]),
             **{key: float(row[key]) for key in STAGES}}
            for dt, row in gaps[:8]
        ],
    }

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    args = parser.parse_args()
    with args.trace.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    if not rows or any(row.get("mode") != "mountain_vista" for row in rows):
        parser.error("expected a nonempty trace from one Mountain Vista visit")
    try:
        ready_at = next(i for i, row in enumerate(rows) if row["ready"] == "1")
    except StopIteration:
        parser.error("trace ended before the world became ready")
    ready = rows[ready_at:]
    marks = [(i, row["marker"]) for i, row in enumerate(ready) if row["event"] == "mark"]
    boundaries = [(0, "ready"), *marks, (len(ready)-1, "end")]
    segments = {f"{label_a}_to_{label_b}": profile(ready[a:b + 1])
                for (a, label_a), (b, label_b) in zip(boundaries, boundaries[1:]) if a < b}
    print(json.dumps({
        "first_ready_trace_ms": float(ready[0]["elapsed_ms"]),
        "settings_seen": sorted({(int(r["render_distance_m"]), int(r["detail_radius"]),
                                  int(r["workers"])) for r in ready}),
        "settings_columns": ["render_distance_m", "detail_radius", "workers"],
        "ready_samples": profile(ready),
        "segments": segments,
        "stage_timing": stage_profile(ready),
        "full_frame": full_frame_profile(ready),
    }, indent=2))


if __name__ == "__main__":
    main()
