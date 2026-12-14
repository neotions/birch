"""Build original 16px terrain accents and multi-resolution Flux badge with the standard library."""
from pathlib import Path
import math
import random
import struct
import zlib

root = Path(__file__).resolve().parents[1] / "games/dangerous_cavern"


def png(n, pixels):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    rows = b"".join(b"\0" + bytes(pixels[y*n*4:(y+1)*n*4]) for y in range(n))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n,n,8,6,0,0,0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def detail(name, seed):
    rng = random.Random(seed)
    tile = [0]*1024

    def dot(x,y,bright,weight=26):
        i = ((y%16)*16 + x%16)*4
        tile[i:i+4] = [220,211,178,weight] if bright else [29,24,33,weight]

    for _ in range(17):
        x,y = rng.randrange(16),rng.randrange(16)
        bright = rng.randrange(2)
        dot(x,y,bright)
        if name in ("gravel","bone","moss","foliage"):
            dot(x+1,y,bright,22)
            if rng.randrange(2):
                dot(x,y+1,bright,18)
        if name in ("pine","grain","flowstone","birch","slate"):
            for t in range(rng.randrange(2,7)):
                vertical = name in ("pine","flowstone")
                dot(x if vertical else x+t, y+t if vertical else y+t//5, bright,
                    16 if name=="flowstone" else 53 if name=="birch" and not bright else 27)
    if name in ("brick","shingles","grain"):
        for y in (0,8):
            for x in range(16):
                dot(x,y,False,44)
                dot(x,y+1,True,17)
                if name!="grain":
                    dot(y,x//2+y,False,40)
    (root/"textures"/(name+".png")).write_bytes(png(16,tile))


for i, name in enumerate("gravel bone moss foliage pine grain flowstone birch slate brick shingles".split()):
    detail(name, 4744+i)


# Coordinates run along the wand from the heel to the crystal. Broaden the
# facets and omit sparkles below 32px to preserve the crystal and brass band.
def badge(n):
    def color(x,y):
        u = (x-y)*.5+.5
        v = (x+y-1)*.5 / (1.31 if n<=24 else 1)
        a = abs(v)
        if .104 < u < .472 and a < .057 and u > .104 + .45*a:
            return (89,55,43) if v>0 else (54,33,31)
        if .45 < u < .514 and a < .073:
            return (251,191,91) if v<0 else (181,111,43)
        if .51 <= u < .754 and a < .043:
            return (178,113,232) if v<0 else (95,57,148)
        if .723 <= u < .808 and a < .102:
            return (211,151,255) if v<0 else (138,73,207)
        if .807 <= u < .929 and a < min(.064,(.929-u)*1.6):
            return (255,249,255) if v<0 else (222,190,255)
        if n>=32 and any(abs(x-i)+abs(y-j)<k for i,j,k in
                         ((.68,.081,.018),(.936,.25,.02),(.83,.332,.012))):
            return (236,193,255)
    data=[]
    for y in range(n):
        for x in range(n):
            hits=[c for i in range(4) for j in range(4)
                  if (c:=color((x+(i+.5)/4)/n,(y+(j+.5)/4)/n))]
            data.extend([sum(col)//len(hits) for col in zip(*hits)] + [round(255*len(hits)/16)] if hits else [0]*4)
    return png(n,data)


images = [(n,badge(n)) for n in (16,24,32,48,64,128,256)]
directory = struct.pack("<HHH",0,1,len(images))
offset = 6+16*len(images)
for n,image in images:
    directory += struct.pack("<BBBBHHII",n%256,n%256,0,0,1,32,len(image),offset)
    offset += len(image)
(root/"flux.ico").write_bytes(directory+b"".join(image for _,image in images))
