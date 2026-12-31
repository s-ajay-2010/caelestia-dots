#!/usr/bin/env python3
"""Draws a reference/layout/*.txt file as HTML, to check that the file alone describes the panel.
Usage: render-layout.py <layout.txt> <x> <y> <out.html>     run from the repo root; x,y = panel position on a 1920x1080 screen"""
import html, json, re, sys

f, X, Y, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
T = json.load(open("reference/tokens.json"))["colour"]
P = json.load(open("reference/material-shapes.json"))["shapes"]
ROOT = __import__("os").getcwd()


def colour(s):
    m = re.search(r"(t\.\w+|#[0-9a-f]{6}|\b(?:" + "|".join(sorted(T["opaque"], key=len, reverse=True)) + r")\b|transparent)(?: (\d+)%)?", s)
    if not m:
        return "none"
    c = "transparent" if m[1] == "transparent" else T["translucent"][m[1][2:]] if m[1].startswith("t.") else T["opaque"].get(m[1], m[1])
    return c + format(round(int(m[2]) * 2.55), "02x") if m[2] and c.startswith("#") else c


els = []
for l in open(f):
    m = re.match(r" *- (\S+) (-?[\d.]+),(-?[\d.]+) ([\d.]+)×([\d.]+)(.*)", l)
    if not m or m[1] == "Elevation":
        continue
    x, y, w, h, rest = float(m[2]) + X, float(m[3]) + Y, float(m[4]), float(m[5]), m[6]
    box = f"left:{x}px;top:{y}px;width:{w}px;height:{h}px;"
    if o := re.search(r"opacity (\d+)%", rest): box += f"opacity:{int(o[1]) / 100};"
    if o := re.search(r" rot (-?\d+)", rest): box += f"transform:rotate({o[1]}deg);"
    if t := re.search(r'"(.*)" (icon|\S.*?) ([\d.]+)px w(\d+) (.*?) ink ([\d.]+)×([\d.]+)(.*)', rest):
        text, fam, px, wt, col, iw, ih, ax = t.groups()
        var = {"wght": wt, "opsz": max(20, min(48, float(px) * .75)) if fam == "icon" else float(px) * .75}
        var |= {"FILL": 1 if "FILL" in ax else 0, "GRAD": -25} if fam == "icon" else {"ROND": 25} if fam == "GSF" else {}
        if a := re.search(r"wdth (\d+)", ax): var["wdth"] = a[1]
        fam = {"icon": "MSR", "GSF": "GSF"}.get(fam, fam)
        axes = ",".join(f"'{k}' {v}" for k, v in var.items())
        els.append(f"<div style=\"{box}font:{wt} {px}px/1 '{fam}';line-height:{h if float(ih) < float(px) * 1.9 else 21}px;color:{colour(col)};font-variation-settings:{axes};{'overflow:hidden;text-overflow:ellipsis;' if 'elided' in ax else ''}text-align:{'center' if 'centred' in ax else 'right' if 'right' in ax else 'left'};white-space:{'pre' if float(ih) < float(px) * 1.9 else 'normal'}\">{html.escape(text)}</div>")
    elif s := re.search(r"shape (\w+) (.*)", rest):
        els.append(f"<svg viewBox='0 0 1 1' preserveAspectRatio=none style='{box}'><path d='{P[s[1]]['path']}' fill='{colour(s[2])}'/></svg>")
    elif r := re.search(r" r(\[[^\]]*\]|[\d.]+) (.*)", rest):
        rad = " ".join(v + "px" for v in r[1].strip("[]").split())
        b = re.search(r"border (\d+) (.*)", r[2])
        els.append(f"<div style='{box}box-sizing:border-box;border-radius:{rad};background:{colour(r[2].split('border')[0])};{'border:%spx solid %s' % (b[1], colour(b[2])) if b else ''}'></div>")
open(out, "w").write(f"""<!DOCTYPE html><meta charset=utf-8><style>
@font-face{{font-family:GSF;src:url("file://{ROOT}/.config/quickshell/caelestia/assets/google-sans-flex/GoogleSansFlex-VariableFont_GRAD,ROND,opsz,slnt,wdth,wght.ttf");font-weight:1 1000;font-stretch:25% 151%}}
@font-face{{font-family:MSR;src:url("file://{ROOT}/reference/fonts/MaterialSymbolsRounded.ttf");font-weight:100 700}}
@font-face{{font-family:Rubik;src:url("file://{ROOT}/reference/fonts/Rubik.ttf");font-weight:300 900}}
body{{margin:0;background:#1d1c1f}}body>*{{position:absolute}}</style>""" + "\n".join(els))
