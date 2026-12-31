#!/usr/bin/env python3
"""Turns raw dumps from Dump.qml into reference/layout/*.txt. Usage: clean-layout.py <raw folder> <output folder>"""
import math, pathlib, re, sys

SHAPES = "Circle Square Slanted Arch Fan Arrow SemiCircle Oval Pill Triangle Diamond ClamShell Pentagon Gem Sunny VerySunny Cookie4Sided Cookie6Sided Cookie7Sided Cookie9Sided Cookie12Sided Ghostish Clover4Leaf Clover8Leaf Burst SoftBurst Boom SoftBoom Flower Puffy PuffyDiamond PixelCircle PixelTriangle Bun Heart".split()
VISIBLE = re.compile(r' icon | w\d+ | r[\d\[]|shape#|Image|Icon|Wavy|Bars|Spark|Canvas|Mask|Switch|Slider|Progress|Bar\b')


def parse(text):
    root = {"line": "", "kids": []}
    stack = [(-1, root)]
    for l in text.splitlines():
        m = re.match(r"( *)- (.*)", l)
        if not m:
            continue
        d, node = len(m[1]) // 2, {"line": m[2], "kids": []}
        while stack[-1][0] >= d:
            stack.pop()
        stack[-1][1]["kids"].append(node)
        stack.append((d, node))
    return root


def tidy(s):
    s = re.sub(r"shape#(\d+)", lambda m: "shape " + SHAPES[int(m[1])], s).replace("GoogleSansFlex", "GSF")
    # A rotated item reports where its top left corner ended up. Print the unrotated box instead.
    m = re.match(r"(\S+) (-?[\d.]+),(-?[\d.]+) ([\d.]+)×([\d.]+)(.*? rot (-?[\d.]+).*)", s)
    if m:
        px, py, w, h, a = *(float(m[i]) for i in (2, 3, 4, 5)), math.radians(float(m[7]))
        x = px + (w * math.cos(a) - h * math.sin(a)) / 2 - w / 2
        y = py + (w * math.sin(a) + h * math.cos(a)) / 2 - h / 2
        s = f"{m[1]} {round(x, 1):g},{round(y, 1):g} {m[4]}×{m[5]}{m[6]}"
    return s


def emit(node, depth, out):
    for k in node["kids"]:
        # Skip wrappers that draw nothing and hold a single child
        if depth and len(k["kids"]) == 1 and not VISIBLE.search(k["line"]):
            emit(k, depth, out)
            continue
        out.append("  " * depth + "- " + tidy(k["line"]))
        emit(k, depth + 1, out)


src, dst = map(pathlib.Path, sys.argv[1:3])
dst.mkdir(exist_ok=True)
for f in sorted(src.glob("*.txt")):
    out = []
    emit(parse(f.read_text()), 0, out)
    (dst / f.name).write_text("\n".join(out) + "\n")
