"""Render the BitTitan badge from the Ion Titan's brick model, using only the standard library.

The brick list below is copied from ion_body(), walker_leg() and the shared left arm in
games/bittitan/visuals.cpp (default pose, friendly paint). Update both together.
Use --icon-only to rebuild the transparent Windows icon without rendering the store art.
"""
from pathlib import Path
import math
import struct
import sys
import zlib

root = Path(__file__).resolve().parents[1] / "games/bittitan"

# Palette from visuals.cpp: iron, rubber, steel, bone, and the Ion paint and signal colors.
IRON, RUBBER, STEEL, BONE = (.19, .23, .25), (.085, .11, .12), (.43, .50, .51), (.57, .56, .50)
HULL, ENERGY, POD = (.56, .60, .64), (.20, .68, 1.0), (.24, .76, 1.0)

prims = []  # (center, (sx, sy, sz), basis, color, glowing)
AXES = ((1, 0, 0), (0, 1, 0), (0, 0, 1))


def brick(c, size, color, glow=False):
    prims.append((c, size, AXES, color, glow))


def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def add(a, b): return tuple(x + y for x, y in zip(a, b))
def mul(a, k): return tuple(x * k for x in a)
def dot(a, b): return sum(x * y for x, y in zip(a, b))
def cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def unit(a): n = math.sqrt(dot(a, a)); return tuple(x / n for x in a)


def strut(a, b, width, thick, color, glow=False):
    axis = sub(b, a)
    d = math.sqrt(dot(axis, axis))
    z = mul(axis, 1 / d)
    x = unit(cross((0, 1, 0), z) if abs(z[1]) < .97 else cross((0, 0, 1), z))
    y = cross(z, x)
    prims.append((mul(add(a, b), .5), (width, thick, d), (x, y, z), color, glow))


def leg(hip, foot, width, armor):
    ankle = add(foot, (0, .28, .10))
    mid = tuple(h + (a - h) * .52 for h, a in zip(hip, ankle))
    knee = add(mid, (0, .09, -.38 - max(0, foot[1]) * .36))
    strut(hip, knee, width * .81, width * .78, IRON)
    strut(knee, ankle, width * .67, width * .62, STEEL)
    strut(add(hip, (0, -.03, .14)), add(ankle, (0, 0, .16)), width * .23, width * .23, BONE)
    brick(knee, (width * 1.1, .37, width), armor)
    brick(add(foot, (0, .16, -.10)), (width, .27, .9), armor)
    brick(add(foot, (0, .06, -.15)), (width * 1.12, .12, 1.0), RUBBER)


# ion_body
brick((0, 1.66, 0), (1.16, .44, .92), IRON)
brick((0, 2.26, .06), (1.38, .98, 1.08), HULL)
brick((0, 2.34, -.52), (.76, .68, .16), RUBBER)
brick((0, 2.34, -.60), (.54, .48, .10), STEEL)
brick((0, 2.34, -.66), (.34, .30, .08), (.84, .96, 1.0), True)
brick((0, 2.86, -.12), (.98, .24, 1.06), HULL)
brick((0, 2.82, -.67), (.64, .08, .07), ENERGY, True)
for s in (-1, 1):
    brick((s * .84, 2.66, .02), (.48, .66, 1.04), HULL)
    brick((s * .88, 2.96, .02), (.52, .12, 1.08), STEEL)
    brick((s * .48, 2.28, .66), (.44, .94, .38), IRON)
    for i in range(4):
        brick((s * .48, 1.98 + .2 * i, .86), (.32, .07, .06), ENERGY, True)
brick((-.88, 3.16, -.18), (.40, .36, .88), IRON)
brick((-.88, 3.16, -.64), (.22, .22, .08), POD, True)
brick((-.96, 2.26, -.46), (.48, .44, 1.18), HULL)
brick((-.96, 2.26, -1.28), (.58, .24, .94), IRON)
for s in (-1, 0, 1):
    brick((-.96 + s * .22, 2.26, -1.36), (.09, .12, 1.12), ENERGY, True)
# Free left arm from mech()
strut((.95, 2.42, .01), (1.12, 1.98, .16), .29, .27, RUBBER)
strut((1.12, 1.98, .16), (1.04, 1.68, -.19), .26, .24, STEEL)
brick((1.12, 1.98, .16), (.35, .26, .29), BONE)
brick((1.04, 1.68, -.19), (.32, .30, .33), HULL)
for x in (-.08, .08):
    brick((1.04 + x, 1.51, -.245), (.095, .15, .18), IRON)
for sign in (-1, 1):
    strut((sign * .31, 1.71, .43), (sign * .62, 2.02, .59), .19, .16, STEEL)
leg((-.55, 1.67, 0), (-.55, 0, 0), .58, HULL)
leg((.55, 1.67, 0), (.55, 0, 0), .58, HULL)

YAW, PITCH = math.radians(-27), math.radians(-13)
LIGHT = unit((-.45, .75, -.55))


def view(p):
    c, s = math.cos(YAW), math.sin(YAW)
    x, y, z = p[0] * c + p[2] * s, p[1], -p[0] * s + p[2] * c
    c, s = math.cos(PITCH), math.sin(PITCH)
    return (-x, y * c - z * s, y * s + z * c)  # screen x, up, depth (small is near)


def turn(v):
    return view(v)  # linear, so directions rotate the same way


faces = []
for center, size, basis, color, glow in prims:
    for axis in range(3):
        for sign in (-1, 1):
            n = mul(basis[axis], sign)
            o = [i for i in range(3) if i != axis]
            # Wind a rectangle around the face center.
            f = add(center, mul(basis[axis], sign * size[axis] / 2))
            u, w = mul(basis[o[0]], size[o[0]] / 2), mul(basis[o[1]], size[o[1]] / 2)
            quad = [add(f, add(mul(u, a), mul(w, b))) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            vn = unit(sub(view(n), view((0, 0, 0))))
            if vn[2] >= 0:
                continue
            pts = [view(q) for q in quad]
            depth = sum(p[2] for p in pts) / 4
            lit = 1.0 if glow else .36 + .84 * max(0, dot(vn, LIGHT))
            faces.append((depth, pts, tuple(min(1, c * lit) for c in color), glow))
faces.sort(key=lambda f: -f[0])

xs = [p[0] for f in faces for p in f[1]]
ys = [p[1] for f in faces for p in f[1]]
x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)



def render(W, H, cell, fill, *, transparent=False):
    """Draw the model with a z-buffer. Only the store renders use a backdrop and floor."""
    scale = H * fill / max(x1 - x0, y1 - y0)
    ox = W / 2 - (x0 + x1) / 2 * scale
    oy = H * (.5 if transparent else .535) + (y0 + y1) / 2 * scale

    def to_px(p):
        return (ox + p[0] * scale, oy - p[1] * scale)

    def background(x, y):
        u, v = x / W, y / H
        d = math.hypot((u - .5) * W / H, v - .46)
        glow = max(0, 1 - d / .55) ** 2
        base = [.045 + .05 * v, .075 + .06 * v, .095 + .07 * v]
        col = [base[0] + .02 * glow, base[1] + .22 * glow, base[2] + .36 * glow]
        return [min(255, int(c * 255)) for c in col] + [255]

    if transparent:
        master = [None] * (W * H)
    else:
        master = [background(x + .5, y + .5) for y in range(H) for x in range(W)]

        fx, fy = to_px(view((0, 0, -.1)))  # contact shadow under the feet
        for y in range(max(0, int(fy - 55)), min(H, int(fy + 55))):
            for x in range(max(0, int(fx - 520)), min(W, int(fx + 520))):
                k = ((x - fx) / 470) ** 2 + ((y - fy) / 44) ** 2
                if k < 1:
                    m = master[y * W + x]
                    for i in range(3):
                        m[i] *= 1 - .55 * (1 - k)

    mask = [0] * (W * H)
    zbuf = [1e9] * (W * H)
    for _, pts, color, glow in faces:
        q = [to_px(p) for p in pts]
        # Depth is affine across a planar face; solve it from three corners.
        (ax, ay), (bx, by), (cx0, cy0) = q[0], q[1], q[2]
        det = (bx - ax) * (cy0 - ay) - (cx0 - ax) * (by - ay)
        if abs(det) < 1e-9:
            continue
        db, dc = pts[1][2] - pts[0][2], pts[2][2] - pts[0][2]
        gx = (db * (cy0 - ay) - dc * (by - ay)) / det
        gy = (dc * (bx - ax) - db * (cx0 - ax)) / det
        px0, px1 = max(0, int(min(p[0] for p in q))), min(W - 1, int(max(p[0] for p in q)) + 1)
        py0, py1 = max(0, int(min(p[1] for p in q))), min(H - 1, int(max(p[1] for p in q)) + 1)
        rgb = [int(c * 255) for c in color]
        for y in range(py0, py1 + 1):
            for x in range(px0, px1 + 1):
                cx, cy = x + .5, y + .5
                sides = [(q[(i + 1) % 4][0] - q[i][0]) * (cy - q[i][1])
                         - (q[(i + 1) % 4][1] - q[i][1]) * (cx - q[i][0]) for i in range(4)]
                if all(s >= 0 for s in sides) or all(s <= 0 for s in sides):
                    z = pts[0][2] + gx * (cx - ax) + gy * (cy - ay)
                    if z > zbuf[y * W + x]:
                        continue
                    zbuf[y * W + x] = z
                    master[y * W + x] = [*rgb, 255]
                    mask[y * W + x] = 255 if glow else 0

    # Bloom: blur the emissive mask on a coarse grid and add it as cool light.
    BW, BH = W // cell, H // cell
    grid = [sum(mask[(by * cell + j) * W + bx * cell + i] for j in range(cell) for i in range(cell))
            / cell / cell / 255 for by in range(BH) for bx in range(BW)]

    def blur(g, w, h, r):
        out = [0.0] * (w * h)
        for y in range(h):
            for x in range(w):
                lo, hi = max(0, x - r), min(w, x + r + 1)
                out[y * w + x] = sum(g[y * w + lo:y * w + hi]) / (2 * r + 1)
        return out

    def transpose(g, w, h): return [g[y * w + x] for x in range(w) for y in range(h)]

    for _ in range(2):
        grid = transpose(blur(transpose(blur(grid, BW, BH, 3), BW, BH), BH, BW, 3), BH, BW)
    for y in range(H):
        for x in range(W):
            g = grid[min(BH - 1, y // cell) * BW + min(BW - 1, x // cell)] * 2.4
            m = master[y * W + x]
            if g > 0 and m is not None:
                m[0] = min(255, m[0] + 60 * g)
                m[1] = min(255, m[1] + 180 * g)
                m[2] = min(255, m[2] + 255 * g)
    return master


def downsample(master, W, w, h):
    k = W // w
    out = bytearray()
    for y in range(h):
        for x in range(w):
            px = [master[(y * k + j) * W + x * k + i] for j in range(k) for i in range(k)]
            # Only geometry contributes RGB. Coverage supplies straight alpha so
            # tiny sloped edges stay clean against both light and dark taskbars.
            covered = [p for p in px if p is not None]
            if not covered:
                out += bytes(4)
                continue
            out += bytes(int(sum(p[c] for p in covered) / len(covered)) for c in range(3))
            out.append(round(255 * len(covered) / len(px)))
    return out


def png(w, h, pixels):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    rows = b"".join(b"\0" + bytes(pixels[y * w * 4:(y + 1) * w * 4]) for y in range(h))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


(root / "art").mkdir(exist_ok=True)
icon = render(1536, 1536, 16, .95, transparent=True)
(root / "art/bittitan-icon.png").write_bytes(png(512, 512, downsample(icon, 1536, 512, 512)))
images = [(n, png(n, n, downsample(icon, 1536, n, n))) for n in (16, 24, 32, 48, 64, 128, 256)]
del icon
directory = struct.pack("<HHH", 0, 1, len(images))
offset = 6 + 16 * len(images)
for n, image in images:
    directory += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(image), offset)
    offset += len(image)
(root / "titan.ico").write_bytes(directory + b"".join(image for _, image in images))
if "--icon-only" not in sys.argv:
    square = render(1536, 1536, 16, .80)
    (root / "art/bittitan-logo.png").write_bytes(png(512, 512, downsample(square, 1536, 512, 512)))
    cover = render(1950, 1500, 15, .86)
    (root / "art/bittitan-cover-650x500.png").write_bytes(png(650, 500, downsample(cover, 1950, 650, 500)))
