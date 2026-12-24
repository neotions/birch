"""Compare human and bot inputs from dedicated host stderr, grouped by map and mode."""
import sys
from collections import defaultdict


def percentile(hist, fraction):
    total = sum(hist)
    if not total:
        return None
    count = 0
    for ticks, n in enumerate(hist):
        count += n
        if count >= fraction * total:
            return ticks


def summarize(lines):
    groups = defaultdict(lambda: [[0] * 128 for _ in range(2)])
    for line in lines:
        if not line.startswith("PILOTS1 "):
            continue
        values = list(map(int, line.split()[1:]))
        if len(values) != 132 or min(values) < 0:
            raise ValueError("invalid pilot metrics")
        arena, mode, source, burst, *sample = values
        group = groups[arena, mode, burst]
        group[source] = [a + b for a, b in zip(group[source], sample)]
    for (arena, mode, burst), pair in sorted(groups.items()):
        yield f"Map {arena}, {'deathmatch' if mode else 'domination'}, burst {burst} ticks"
        for label, row in zip(("bots", "humans"), pair):
            ticks, moving, sprint, strafe, slide, grapple, firing, *hist = row
            if not ticks:
                yield f"{label} no samples"
                continue
            holds = [percentile(hist, p) for p in (.25, .5, .75)]
            yield (f"{label} {ticks/3600:.1f} pilot-min, moving {moving/ticks:.1%}, "
                   f"sprint {sprint/ticks:.1%}, strafe {strafe/ticks:.1%}, "
                   f"fire {firing/ticks:.1%}, slides/min {slide*3600/ticks:.2f}, "
                   f"grapples/min {grapple*3600/ticks:.2f}, "
                   f"AR trigger holds {sum(hist)}, p25/50/75 ticks {holds}")
        if min(sum(row[7:]) for row in pair) < 100:
            yield "Need 100 completed AR holds per source for a suggestion."
            continue
        bot, human = (percentile(row[7:], .5) for row in pair)
        delta = human - bot
        step = 0 if abs(delta) < 2 else (1 if delta > 0 else -1)
        if 8 <= burst + step <= 24 and step:
            yield f"Test burstTicks={burst + step} on held-out matches before adopting."
        else:
            yield "Keep current burstTicks."


if __name__ == "__main__":
    for result in summarize(sys.stdin):
        print(result)
