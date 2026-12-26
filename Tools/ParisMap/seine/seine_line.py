"""The one description of the Paris Seine's edges (cm, +X north, +Y east): centre line with rounded corners, wall faces,
stairs, infantry strip, bridges. Pure python: used by the Blender build, the kit layout, place.py and the checks.

    python seine_line.py        # writes Saved/Paris/seine/river_edge.json for the other agents
"""
import json
import math
import os

ROOT = "D:/UE5Projects/RTS_Survival"
LAYOUT = ROOT + "/MapDesigner/ParisCoop/paris_A.layout.json"
OUT = ROOT + "/Saved/Paris/seine/river_edge.json"

HALF_BED = 3500.0           # wall face to centre line
WALL_BACK = 260.0           # the wall mesh reaches this far behind its face
BED_Z = -480.0
FILLET_R = 20000.0          # corner rounding of the centre line, at most 0.9 m off the layout polyline

_L = json.load(open(LAYOUT))
SEINE = next(r for r in _L["regions"] if r["id"] == "seine_bed")["line"]
FEAT = {f["id"]: f for f in _L["features"]}
PATHS = {p["id"]: p for p in _L["paths"]}


def _unit(a, b):
    d = math.hypot(b[0] - a[0], b[1] - a[1])
    return (b[0] - a[0]) / d, (b[1] - a[1]) / d


def centre_line(step=200.0):
    """Points every `step` cm from the east end to the west end: [(x, y, yaw of the north-pointing normal)]."""
    pts = [tuple(SEINE[0])]
    for a, p, b in zip(SEINE, SEINE[1:], SEINE[2:]):
        u, v = _unit(a, p), _unit(p, b)
        turn = math.atan2(u[0] * v[1] - u[1] * v[0], u[0] * v[0] + u[1] * v[1])
        t = abs(math.tan(turn / 2)) * FILLET_R
        s, e = (p[0] - u[0] * t, p[1] - u[1] * t), (p[0] + v[0] * t, p[1] + v[1] * t)
        n = max(2, int(abs(turn) * FILLET_R / step) + 1)
        side = 1 if turn > 0 else -1
        c = (s[0] - side * u[1] * FILLET_R, s[1] + side * u[0] * FILLET_R)
        a0 = math.atan2(s[1] - c[1], s[0] - c[0])
        pts += [(c[0] + FILLET_R * math.cos(a0 + turn * k / n), c[1] + FILLET_R * math.sin(a0 + turn * k / n))
                for k in range(n + 1)]
    pts.append(tuple(SEINE[-1]))
    dense, carry = [], 0.0
    for a, b in zip(pts, pts[1:]):
        ln = math.hypot(b[0] - a[0], b[1] - a[1])
        if ln < 1e-6:
            continue
        s = carry
        while s < ln:
            dense.append((a[0] + (b[0] - a[0]) * s / ln, a[1] + (b[1] - a[1]) * s / ln, _unit(a, b)))
            s += step
        carry = s - ln
    # travelling east to west (dy < 0): the north normal of (dx, dy) is (-dy, dx)
    return [(x, y, math.degrees(math.atan2(u[0], -u[1]))) for x, y, u in dense]


LINE = centre_line()


def at_y(y):
    for a, b in zip(LINE, LINE[1:]):
        if b[1] <= y <= a[1]:
            t = (y - a[1]) / (b[1] - a[1])
            return a[0] + (b[0] - a[0]) * t, y, a[2] + (b[2] - a[2]) * t
    raise ValueError(y)


def offset(off):
    """The line moved to the north by off cm."""
    return [(x + math.cos(math.radians(n)) * off, y + math.sin(math.radians(n)) * off, n) for x, y, n in LINE]


FACE = {1: offset(HALF_BED), -1: offset(-HALF_BED)}


def face_at_y(side, y):
    """Point on the wall face (side 1 = north, -1 = south) at map Y: (x, y, normal yaw of the north direction)."""
    ln = FACE[side]
    for a, b in zip(ln, ln[1:]):
        if b[1] <= y <= a[1]:
            t = (y - a[1]) / (b[1] - a[1])
            return a[0] + (b[0] - a[0]) * t, y, a[2] + (b[2] - a[2]) * t
    raise ValueError(y)


# ---- infantry ground on the bed --------------------------------------------------------------------------------------
STRIP_EAST, STRIP_WEST = 22500.0, -26500.0
STRIP_HALF = 250.0
STAIR_RUN = 920.0           # a stair reaches this far from the wall face into the bed
BRIDGE = (-3850.0, -20000.0, 7.0)                           # Bir-Hakeim: its centre pier stands on the centre line
STAIR_SIDES = {"st_e_n": 1, "st_e_s": -1, "st_metro_n": 1, "st_metro_s": -1, "st_w_n": 1, "st_w_s": -1, "st_sov_n": 1}


def _detour(y):
    """The strip swings 13 m north of the line to pass the centre pier of Bir-Hakeim."""
    d = abs(y - (BRIDGE[1] + 250.0))
    t = max(0.0, min(1.0, (3700.0 - d) / 2300.0))
    return 1300.0 * t * t * (3 - 2 * t)


def strip():
    """Centre of the 5 m strip, east to west: [(x, y)]."""
    out = []
    for x, y, n in LINE:
        if STRIP_WEST <= y <= STRIP_EAST:
            d, a = _detour(y), math.radians(n)
            out.append((x + math.cos(a) * d, y + math.sin(a) * d))
    for y in (STRIP_EAST, STRIP_WEST):
        x = at_y(y)[0]
        out.insert(0 if y > 0 else len(out), (x, y))
    return out


def stairs():
    """{path id: dict(side, yaw of the stair's downhill direction, top (wall face), foot, link = (foot, strip point))}, cm."""
    out = {}
    for pid, side in STAIR_SIDES.items():
        y0 = PATHS[pid]["points"][-1][1]
        cx, cy, n = at_y(y0)
        if pid == "st_metro_s":                             # next to the metro station: straight along X
            n = 0.0
            top = face_at_y(side, y0)[:2]
        else:
            a = math.radians(n)
            top = (cx + side * HALF_BED * math.cos(a), cy + side * HALF_BED * math.sin(a))
        yaw = n + (180.0 if side > 0 else 0.0)
        c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        foot = (top[0] + c * STAIR_RUN, top[1] + s_ * STAIR_RUN)
        out[pid] = {"side": side, "yaw": yaw, "top": top, "foot": foot, "link": (foot, (cx, cy))}
    return out


def main():
    thin = lambda ln: [[round(x, 1), round(y, 1), round(n, 2)] for x, y, n in ln[::5]]
    out = {
        "units": "cm, +X north, +Y east; each point is [x, y, yaw of the normal that points north]",
        "bed_z": BED_Z, "street_z": 0, "half_bed": HALF_BED, "wall_depth_behind_face": WALL_BACK,
        "landscape_rule": "distance d from centre_line: z = 0 for d >= 3680, z = -480 for d <= 3520, straight slope between; "
                          "the wall mesh hides that slope (face at 3500, back at 3760, top 4 cm above the street)",
        "strip_half_width": STRIP_HALF, "strip": [[round(v) for v in p] for p in strip()[::3]],
        "stairs": {k: {"yaw": round(v["yaw"], 2), "top": [round(q) for q in v["top"]], "foot": [round(q) for q in v["foot"]],
                       "link": [[round(q) for q in p] for p in v["link"]]} for k, v in stairs().items()},
        "centre_line": thin(LINE), "north_face": thin(FACE[1]), "south_face": thin(FACE[-1]),
    }
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    json.dump(out, open(OUT, "w"))
    print("wrote", OUT, len(LINE))


if __name__ == "__main__":
    main()
    import math as m
    print("metro south face", [tuple(round(v, 1) for v in face_at_y(-1, y)) for y in (12300, 13000, 13700, 14000)])
    # largest distance of the rounded line from the layout polyline
    def d2(p, a, b):
        t = max(0, min(1, ((p[0]-a[0])*(b[0]-a[0])+(p[1]-a[1])*(b[1]-a[1]))/((b[0]-a[0])**2+(b[1]-a[1])**2)))
        return m.hypot(p[0]-a[0]-t*(b[0]-a[0]), p[1]-a[1]-t*(b[1]-a[1]))
    print("max off layout line", max(min(d2(p, a, b) for a, b in zip(SEINE, SEINE[1:])) for p in LINE))
