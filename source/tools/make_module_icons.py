#!/usr/bin/env python3
"""Makes ModuleIcons.h (points of the modules' line icons) from tools/module_icons.json.

Each drawing is SVG markup in a 24 x 24 box, drawn with round 2-wide strokes. `class="a"` = the part in the
accent colour. `cut="x y r"` on a <g> takes that circle out of it (room for a small second picture).
Most shapes are from Lucide (ISC License, THIRD_PARTY_NOTICES.md); the rest are our own.

  python3 tools/make_module_icons.py           write ModuleIcons.h
  python3 tools/make_module_icons.py --check   only compare
"""
import json
import math
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOLERANCE = 0.03   # how far a flattened curve may be from the real one, in 1/24 of the icon


def mul(m, n):
    a, b, c, d, e, f = m
    g, h, i, j, k, l = n
    return (a * g + c * h, b * g + d * h, a * i + c * j, b * i + d * j, a * k + c * l + e, b * k + d * l + f)


def matrix(text):
    m = (1, 0, 0, 1, 0, 0)
    for name, args in re.findall(r"(\w+)\(([^)]*)\)", text or ""):
        v = [float(x) for x in re.split(r"[\s,]+", args.strip())]
        if name == "translate":
            n = (1, 0, 0, 1, v[0], v[1] if len(v) > 1 else 0)
        elif name == "scale":
            n = (v[0], 0, 0, v[-1], 0, 0)
        elif name == "rotate":
            c, s = math.cos(math.radians(v[0])), math.sin(math.radians(v[0]))
            n = (c, s, -s, c, 0, 0)
            if len(v) == 3:
                n = mul(mul((1, 0, 0, 1, v[1], v[2]), n), (1, 0, 0, 1, -v[1], -v[2]))
        else:
            raise ValueError(name)
        m = mul(m, n)
    return m


def arc(p0, rx, ry, turn, large, sweep, p1):
    """SVG end-point arc -> points after p0 (SVG 1.1 F.6.5)."""
    if rx == 0 or ry == 0 or p0 == p1:
        return [p1]
    rx, ry = abs(rx), abs(ry)
    phi = math.radians(turn)
    c, s = math.cos(phi), math.sin(phi)
    dx, dy = (p0[0] - p1[0]) / 2, (p0[1] - p1[1]) / 2
    x, y = c * dx + s * dy, -s * dx + c * dy
    grow = (x / rx) ** 2 + (y / ry) ** 2
    if grow > 1:
        rx, ry = rx * math.sqrt(grow), ry * math.sqrt(grow)
    k = (rx * ry) ** 2 - (rx * y) ** 2 - (ry * x) ** 2
    k = math.sqrt(max(0, k) / ((rx * y) ** 2 + (ry * x) ** 2)) * (-1 if large == sweep else 1)
    cx, cy = k * rx * y / ry, -k * ry * x / rx
    a0 = math.atan2((y - cy) / ry, (x - cx) / rx)
    a1 = math.atan2((-y - cy) / ry, (-x - cx) / rx)
    d = a1 - a0
    if sweep and d < 0:
        d += 2 * math.pi
    if not sweep and d > 0:
        d -= 2 * math.pi
    mx, my = (p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2
    r = max(rx, ry)
    n = max(1, math.ceil(abs(d) / (2 * math.acos(max(0, 1 - TOLERANCE / r))))) if r > TOLERANCE else 1
    out = []
    for i in range(1, n + 1):
        a = a0 + d * i / n
        u, v = cx + rx * math.cos(a), cy + ry * math.sin(a)
        out.append((c * u - s * v + mx, s * u + c * v + my))
    out[-1] = p1
    return out


def cubic(p0, p1, p2, p3):
    n = max(2, math.ceil(math.sqrt(max(math.dist(p0, p1) + math.dist(p1, p2) + math.dist(p2, p3), 0.01) / TOLERANCE / 6)))
    out = []
    for i in range(1, n + 1):
        t = i / n
        u = 1 - t
        out.append(tuple(u ** 3 * a + 3 * u * u * t * b + 3 * u * t * t * c + t ** 3 * d for a, b, c, d in zip(p0, p1, p2, p3)))
    return out


COUNT = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "A": 7, "Z": 0}


def path(d):
    """[(points, closed)]"""
    pos = 0
    number = re.compile(r"[\s,]*([+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?)")
    flag = re.compile(r"[\s,]*([01])")
    letter = re.compile(r"[\s,]*([A-Za-z])")
    out, points, start, here, last = [], [], (0, 0), (0, 0), None
    command = None

    def take(n):
        nonlocal pos
        values = []
        for i in range(n):
            m = (flag if command.upper() == "A" and i in (3, 4) else number).match(d, pos)
            if not m:
                raise ValueError(f"bad path {d!r} at {pos}")
            values.append(float(m.group(1)))
            pos = m.end()
        return values

    while d[pos:].strip(" ,\n"):
        m = letter.match(d, pos)
        if m:
            command = m.group(1)
            pos = m.end()
        elif command in "Mm":
            command = "L" if command == "M" else "l"
        up, rel = command.upper(), command.islower()
        v = take(COUNT[up])
        ox, oy = here if rel else (0, 0)
        handle = None
        if up == "M":
            if len(points) > 1:
                out.append((points, False))
            here = start = (ox + v[0], oy + v[1])
            points = [here]
        elif up == "Z":
            out.append((points, True))
            here = start
            points = [here]
        else:
            if up == "L":
                new = [(ox + v[0], oy + v[1])]
            elif up == "H":
                new = [(ox + v[0], here[1])]
            elif up == "V":
                new = [(here[0], oy + v[0])]
            elif up == "A":
                new = arc(here, v[0], v[1], v[2], int(v[3]), int(v[4]), (ox + v[5], oy + v[6]))
            else:
                p = [(ox + v[i], oy + v[i + 1]) for i in range(0, len(v), 2)]
                if up == "S":
                    p.insert(0, (2 * here[0] - last[0], 2 * here[1] - last[1]) if last else here)
                elif up == "Q":
                    q = p[0]
                    p = [tuple(a + (b - a) * 2 / 3 for a, b in zip(here, q)), tuple(a + (b - a) * 2 / 3 for a, b in zip(p[1], q)), p[1]]
                new = cubic(here, *p)
                handle = p[1]
            points += new
            here = new[-1]
        last = handle
    if len(points) > 1:
        out.append((points, False))
    return out


def shape(e):
    n = lambda k, default=0.0: float(e.get(k, default))
    if e.tag == "path":
        return path(e.get("d"))
    if e.tag in ("circle", "ellipse"):
        cx, cy, rx, ry = n("cx"), n("cy"), n("rx", n("r")), n("ry", n("r"))
        return path(f"M{cx - rx} {cy}A{rx} {ry} 0 1 1 {cx + rx} {cy}A{rx} {ry} 0 1 1 {cx - rx} {cy}Z")
    if e.tag == "rect":
        x, y, w, h, r = n("x"), n("y"), n("width"), n("height"), n("rx")
        return path(f"M{x + r} {y}H{x + w - r}A{r} {r} 0 0 1 {x + w} {y + r}V{y + h - r}A{r} {r} 0 0 1 {x + w - r} {y + h}"
                    f"H{x + r}A{r} {r} 0 0 1 {x} {y + h - r}V{y + r}A{r} {r} 0 0 1 {x + r} {y}Z")
    if e.tag == "line":
        return [([(n("x1"), n("y1")), (n("x2"), n("y2"))], False)]
    raise ValueError(e.tag)


def outside(points, closed, cx, cy, r):
    """The pieces of a polyline outside a circle (each edge cut into short steps)."""
    if closed:
        points = points + points[:1]
    fine = [points[0]]
    for a, b in zip(points, points[1:]):
        n = max(1, math.ceil(math.dist(a, b) / 0.1))
        fine += [(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n) for i in range(1, n + 1)]
    keep = [math.dist(p, (cx, cy)) > r for p in fine]
    if all(keep):
        return [(points[:-1] if closed else points, closed)]
    pieces, now = [], []
    for p, k in zip(fine, keep):
        if k:
            now.append(p)
        elif now:
            pieces.append(now)
            now = []
    if now:
        pieces.append(now)
    if closed and len(pieces) > 1 and keep[0] and keep[-1]:
        pieces[0] = pieces.pop() + pieces[0][1:]
    return [(simplify(p), False) for p in pieces if len(p) > 1]


def simplify(points):
    if len(points) < 3:
        return points
    (x0, y0), (x1, y1) = points[0], points[-1]
    length = math.hypot(x1 - x0, y1 - y0) or 1e-9
    far, at = max((abs((x1 - x0) * (y0 - y) - (x0 - x) * (y1 - y0)) / length, i) for i, (x, y) in enumerate(points[1:-1], 1))
    if far < 0.01:
        return [points[0], points[-1]]
    return simplify(points[:at + 1])[:-1] + simplify(points[at:])


def strokes(markup):
    """[(accent, points, closed)]"""
    out = []

    def walk(e, m, accent, cuts):
        m = mul(m, matrix(e.get("transform")))
        accent = accent or e.get("class") == "a"
        if e.get("cut"):
            x, y, r = (float(v) for v in e.get("cut").split())
            cuts = cuts + [(x, y, r)]
        if e.tag in ("g", "svg"):
            for child in e:
                walk(child, m, accent, cuts)
            return
        pieces = [([(m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]) for x, y in p], c) for p, c in shape(e)]
        for cut in cuts:
            pieces = [q for p, c in pieces for q in outside(p, c, *cut)]
        out.extend((accent, p, c) for p, c in pieces)

    walk(ET.fromstring(f"<svg>{markup}</svg>"), (1, 0, 0, 1, 0, 0), False, [])
    return out


def header():
    icons = json.loads((ROOT / "tools/module_icons.json").read_text(encoding="utf-8"))
    points, lines, rows = [], [], []
    for name in sorted(icons):
        first_line, first_point = len(lines), len(points)
        for accent, p, closed in sorted(strokes(icons[name]), key=lambda s: s[0]):
            whole = []
            for x, y in p + (p[:1] if closed else []):
                q = (round(x * 64), round(y * 64))
                if not whole or whole[-1] != q:
                    whole.append(q)
            if len(whole) == 1:
                whole *= 2   # a dot
            lines.append((len(points), len(whole), int(accent)))
            points += whole
        rows.append(f'    {{"{name}", {first_line}, {len(lines) - first_line}, {first_point}, {len(points) - first_point}}},')
    listed = " \\\n".join(f"    X({name}, {i})" for i, name in enumerate(sorted(icons)))
    wrap = lambda cells, n: "\n".join("    " + " ".join(cells[i:i + n]) for i in range(0, len(cells), n))
    return f"""// Made by tools/make_module_icons.py from tools/module_icons.json: do not edit.
// The modules' icons as lines in a 24 x 24 box (1/64 steps), drawn with round 2-wide strokes. Most shapes are
// from Lucide (ISC License, THIRD_PARTY_NOTICES.md).
#pragma once
#include <cstdint>
#include <cstring>

namespace ModuleIcons
{{
struct Line {{ uint16_t first; uint8_t count; uint8_t tone; }};   // tone 1 = the accent colour
struct Icon {{ const char* name; uint16_t firstLine, lines, first, points; }};   // name = the DetailFeature's

inline constexpr int16_t kPoints[][2] = {{
{wrap([f"{{{x},{y}}}," for x, y in points], 14)}
}};

inline constexpr Line kLines[] = {{
{wrap([f"{{{a},{n},{t}}}," for a, n, t in lines], 12)}
}};

inline constexpr Icon kIcons[] = {{
{chr(10).join(rows)}
}};

inline const Icon* Find(const char* name)
{{
    for (const Icon& icon : kIcons)
        if (std::strcmp(icon.name, name) == 0) return &icon;
    return nullptr;
}}
}}

// The icons by the module's name in DetailFeature: X(name, index in kIcons).
#define MODULE_ICON_LIST(X) \\
{listed}
"""


def main():
    target = ROOT / "ModuleIcons.h"
    text = header()
    if "--check" in sys.argv:
        if not target.exists() or target.read_text(encoding="utf-8") != text:
            print("ModuleIcons.h is not what the drawings make: run python3 tools/make_module_icons.py")
            return 1
        return 0
    target.write_text(text, encoding="utf-8")
    print(f"ModuleIcons.h: {len(text)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
