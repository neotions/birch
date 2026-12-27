"""Bake Discord's white symbol into filled trapezoids for the native menu."""

from pathlib import Path
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "scripts"))
from generate_ui_icons import path_segments

# https://cdn.prod.website-files.com/6257adef93867e50d84d30e2/66e3d7f4ef6498ac018f2c55_Symbol.svg
svg = ET.parse(Path(__file__).with_name("discord.svg")).getroot()
if svg.get("viewBox") != "0 0 64 48" or len(svg) != 1 or svg[0].get("fill") != "white":
    raise ValueError("Unexpected Discord symbol")
edges = list(path_segments(svg[0].attrib["d"]))
levels = sorted({round(p.imag, 5) for edge in edges for p in edge})


def x_at(edge, y):
    a, b = edge
    return a.real + (b.real - a.real) * (y - a.imag) / (b.imag - a.imag)


# Between adjacent vertices the crossings stay ordered, including both eye holes.
with Path(sys.argv[1]).open("w", encoding="ascii") as output:
    for top, bottom in zip(levels, levels[1:]):
        mid = (top + bottom) / 2
        active = [e for e in edges if min(e[0].imag, e[1].imag) < mid < max(e[0].imag, e[1].imag)]
        active.sort(key=lambda e: x_at(e, mid))
        for left, right in zip(active[::2], active[1::2], strict=True):
            band = (top, bottom, x_at(left, top), x_at(right, top),
                    x_at(left, bottom), x_at(right, bottom))
            print("{" + ", ".join(f"{v:.5f}F" for v in band) + "},", file=output)
