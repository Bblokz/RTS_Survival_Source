"""Where things of the living city may stand: rules on the layout and on what really stands on the map. No Unreal in here, so it can be tested outside.

Things on the map come in as parts: dict(owner, mesh, m = 3x4 matrix local -> world, lo, hi). meshes[mesh] holds the triangles (local cm)."""
import json
import math

LAYOUT = "D:/UE5Projects/RTS_Survival/MapDesigner/Warsaw/warsaw_C.layout.json"
EDGE = (30200, 36700)                       # x, y: inside the play area
CELL = 2000


def seg(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / max(dx * dx + dy * dy, 1.0)))
    return math.hypot(x - a[0] - t * dx, y - a[1] - t * dy)


def apply(m, v): return tuple(m[k][0] * v[0] + m[k][1] * v[1] + m[k][2] * v[2] + m[k][3] for k in range(3))
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def spread(t, apart, most):
    """Points on a triangle, not much further apart than `apart` cm."""
    n = max(1, min(most, int(max(math.dist(t[0], t[1]), math.dist(t[1], t[2]), math.dist(t[2], t[0])) // apart) + 1))
    return [tuple(t[0][k] + (t[1][k] - t[0][k]) * i / n + (t[2][k] - t[0][k]) * j / n for k in range(3)) for i in range(n + 1) for j in range(n + 1 - i)]


class Rules:
    """Roads, lanes, crossings, bases, resources, posts: nothing that blocks may stand there, no smoke may hide them."""
    def __init__(self):
        self.layout = L = json.load(open(LAYOUT, encoding="utf-8")); self.circles = []
        self.ways = [(p["id"], p.get("width", 500) / 2, p["points"]) for p in L["paths"] if p["kind"] in ("road", "lane", "track")]
        for f in L["features"]:
            for q in f.get("points", []) if f["kind"] == "ramp" else []: self.circles.append((q[0], q[1], f["width"] / 2 + 300, f["id"]))
            if "at" not in f: continue
            (x, y), kind = f["at"], f["kind"]
            r = {"capture": 1500, "player_start": f.get("build_radius", 0) + 300, "resource": 1500, "poi": f.get("radius", 0) + 300, "defense_point": 700, "enemy_group": 600, "enemy_spawn": f.get("radius", 0), "gate": 1100}.get(kind)
            if kind == "bridge":
                a = math.radians(f["bearing"]); self.circles += [(x + k * 900 * math.cos(a), y + k * 900 * math.sin(a), f["width"] / 2 + 400, f["id"]) for k in range(-4, 5)]
            elif r: self.circles.append((x, y, r, f["id"]))
        self.craters, self.heaps, self.rubble, self.ruins = ([r for r in L["regions"] if r.get("look") == look and (r.get("blob") or r.get("rect"))] for look in ("crater", "mound", "rubble", "ruin_hard"))

    def why_not(self, x, y, r, but=()):
        """Name of what a thing of radius r would block here, or None."""
        if abs(x) > EDGE[0] or abs(y) > EDGE[1]: return "edge"
        for name, half, pts in self.ways:
            if min(seg(x, y, a, b) for a, b in zip(pts, pts[1:])) < half + r + (60 if half > 400 else 150): return name
        for cx, cy, cr, name in self.circles:
            if name not in but and math.hypot(x - cx, y - cy) < cr + r: return name
        return None

    def open_place(self, x, y, r):
        """The square, yard, park or base this place lies on: no house ever stood there, so no burnt cellar either."""
        for q in self.layout["regions"]:
            if q["kind"] not in ("pad", "shelf") and q.get("look") not in ("park", "zoo", "meadow"): continue
            if "rect" in q:
                (cx, cy), (w, h), a = q["rect"]["at"], q["rect"]["size"], math.radians(q["rect"].get("yaw", 0) or 0); dx, dy = x - cx, y - cy
                if abs(dx * math.cos(a) + dy * math.sin(a)) < w / 2 + r and abs(dy * math.cos(a) - dx * math.sin(a)) < h / 2 + r: return q["id"]
            elif "blob" in q:
                if math.dist((x, y), q["blob"]["at"]) < q["blob"]["r"] + r: return q["id"]
            elif "polygon" in q:
                pts, inside = q["polygon"], False
                for (ax, ay), (bx, by) in zip(pts, pts[1:] + pts[:1]):
                    if seg(x, y, (ax, ay), (bx, by)) < r: return q["id"]
                    if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax: inside = not inside
                if inside: return q["id"]
        return None

    def smoke_hides(self, x, y, along, up, half):
        """Protected ground behind this smoke for the camera, which looks west and down: height covers ground further west."""
        for cx, cy, cr, name in self.circles:
            for k in (0.0, 0.5, 1.0):
                for h in (0.3, 0.62):
                    if math.hypot(x + 0.819 * along * k - cx, y + 0.574 * along * k - up * k * h - cy) < cr * 0.8 + half: return name
        return None


# ---- what the player sees: arm 52 m (the widest zoom), 16:9, field of view 90 ----
NAMED = [("01_hq", 9500, 30500, 60, -90), ("08_power", -10800, -1600, 58, -90), ("10_old_town", 7300, -11800, 58, -90), ("11_royal_route", -8500, -14500, 58, -90), ("12_main_gate", 25800, -18200, 52, -160), ("02", 1500, 21500, 58, -90), ("03", -20000, 30500, 58, -90), ("09", -5800, -7400, 55, -90), ("13", 13500, -10500, 55, 0),
         ("14", -1600, -25000, 58, -90), ("15", -13500, -26700, 58, -90), ("16", 3500, -30500, 58, -90), ("17", 24000, -7600, 55, -90)]      # terrain's own pictures (warsaw_shots.py)
RISE = {"Column_Big": (2600, 1200), "Column_Mid": (2400, 1150), "Column_Thin": (2000, 1000), "Smoulder_Dark": (2300, 1100), "Smoulder_Heavy": (2000, 1000), "Smoulder_Shell": (1700, 900), "Smoulder_Wisp": (1500, 800), "Chimney_Grey": (1000, 900)}      # how far up and off a thread is still clearly seen
def level(x, y): return 1200 if y < -7500 else 0 if y > 12500 or -7500 < y < 0 else -300
def zone(y): return "upper" if y < -9000 else "river road" if y < 0 else "river" if y < 12500 else "praga"
def camera(x, y, pitch=58, yaw=-90, arm=5200.0): p, w = math.radians(pitch), math.radians(yaw); return (x - arm * math.cos(p) * math.cos(w), y - arm * math.cos(p) * math.sin(w), level(x, y) + arm * math.sin(p)), -pitch, yaw
def leaning(kind, x, y, z): up, off = RISE.get(kind, (0, 0)); return [(x, y, z), (x + 0.82 * off, y + 0.57 * off, z + up)]


def on_screen(view, q, edge=0.95):
    """(-1..1, -1..1) from left to right and bottom to top, or None."""
    (cx, cy_, cz), pitch, yaw = view; d = (q[0] - cx, q[1] - cy_, q[2] - cz); c, s, cp, sp = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    f = d[0] * c * cp + d[1] * s * cp + d[2] * sp
    if f <= 0: return None
    a, b = (-s * d[0] + c * d[1]) / f, (-c * sp * d[0] - s * sp * d[1] + cp * d[2]) / f * 16 / 9
    return (round(a, 2), round(b, 2)) if abs(a) < edge and abs(b) < edge else None


# What the player sees first and last counts more, or the search leaves it empty: start, Citadel, south of Praga with its river bank.
FIRST_AND_LAST = [(9500, 30500, 6500, 6500), (21000, -17000, 8000, 8000), (-21000, 22000, 8000, 10500)]
def worth(x, y): return 3.0 if any(abs(x - a) <= p and abs(y - b) <= q for a, b, p, q in FIRST_AND_LAST) else 0.2 if zone(y) == "river" else 1.0


def views():
    """(name, camera, zone, weight): every 20 m, and the named ones."""
    return [("%d,%d" % (x, y), camera(x, y), zone(y), worth(x, y)) for x in range(-28000, 28001, 2000) for y in range(-32000, 32001, 2000)] + [(n, camera(x, y, p, w), zone(y), 8.0) for n, x, y, p, w in NAMED] + [(n + "*", camera(x, y, p, w), zone(y), 8.0) for n, x, y, p, w in NAMED]      # *: not only at the edge


def at_edge(rows, spots): return [i for i, row in enumerate(rows) if any(p and max(abs(p[0]), abs(p[1])) > 0.42 for p in (on_screen(row[1], q, 0.92) for q in spots))]      # big dark smoke belongs here, not over the middle of the picture


def in_views(rows, spots): return [i for i, row in enumerate(rows) if any(on_screen(row[1], q, 0.65 if row[0].endswith("*") else 0.82 if "," in row[0] else 0.92) for q in spots)]


class City:
    """Rays and free ground against the triangles of the placed meshes."""
    def __init__(self, parts, meshes, ground):
        self.parts, self.meshes, self.ground, self.taken, self.grid, self.houses = parts, meshes, ground, [], {}, []
        for p in parts:
            pts = [apply(p["m"], (x, y, z)) for x in (p["lo"][0], p["hi"][0]) for y in (p["lo"][1], p["hi"][1]) for z in (p["lo"][2], p["hi"][2])]
            b = p["box"] = [min(q[k] for q in pts) for k in range(3)] + [max(q[k] for q in pts) for k in range(3)]
            for i in range(int(b[0] // CELL), int(b[3] // CELL) + 1):
                for j in range(int(b[1] // CELL), int(b[4] // CELL) + 1): self.grid.setdefault((i, j), []).append(p)

    def near(self, x0, y0, x1, y1):
        x0, x1, y0, y1, seen = min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1), {}
        for i in range(int(x0 // CELL), int(x1 // CELL) + 1):
            for j in range(int(y0 // CELL), int(y1 // CELL) + 1):
                for p in self.grid.get((i, j), ()):
                    b = p["box"]
                    if b[0] <= x1 and b[3] >= x0 and b[1] <= y1 and b[4] >= y0: seen[id(p)] = p
        return list(seen.values())

    def points(self, p):
        if "pts" not in p: p["pts"] = [apply(p["m"], q) for t in self.meshes[p["mesh"]] for q in spread(t, 90, 12)]
        return p["pts"]

    def in_house(self, x, y, r=0.0):
        """The house whose plot this place lies on. A ruin is hollow: free floor inside it is no free ground."""
        for h in self.houses:
            m, lo, hi = h["m"], h["lo"], h["hi"]; dx, dy = x - m[0][3], y - m[1][3]
            if abs(dx) + abs(dy) > 6000: continue
            s = m[0][0] ** 2 + m[1][0] ** 2; a, b = (dx * m[0][0] + dy * m[1][0]) / s, (dx * m[0][1] + dy * m[1][1]) / s
            if lo[0] - r < a < hi[0] + r and lo[1] - r < b < hi[1] + r: return h["label"]
        return None

    def blocked(self, x, y, r, high=400.0):
        """Name of what stands within r (cm) of this place, from 25 cm up to `high` over the ground."""
        house = self.in_house(x, y, 0.6 * r)
        if house: return house
        for ex, ey, er, name in self.taken:
            if math.hypot(x - ex, y - ey) < er + r: return name
        g = self.ground(x, y)
        for p in self.near(x - r, y - r, x + r, y + r):
            if p["box"][5] < g + 45 or p["box"][2] > g + high: continue
            if any(g + 25 < q[2] < g + high and math.hypot(q[0] - x, q[1] - y) < r for q in self.points(p)): return p["owner"]
        return None

    def free_width(self, x, y, across, extra=None):
        """Widest gap (cm) on a line of 30 m square across a way. extra: (x, y, radius) of something that is only planned."""
        best = run = 0
        for k in range(-15, 16):
            px, py = x + 100 * k * across[0], y + 100 * k * across[1]
            stands = extra and math.hypot(px - extra[0], py - extra[1]) < extra[2] + 50 or self.blocked(px, py, 50, 300.0)
            run = 0 if stands else run + 100; best = max(best, run)
        return best

    def ways_beside(self, rules, x, y, r):
        """[(way, cm between its edge and this thing, narrowest gap on it with this thing, and without)] for every road, convoy way and track within 25 m."""
        rows, kept, self.taken = [], self.taken, []
        for name, half, pts in rules.ways:
            away = min(seg(x, y, a, b) for a, b in zip(pts, pts[1:]))
            if away > 2500 + r: continue
            with_it, without = 3100, 3100
            for a, b in zip(pts, pts[1:]):
                far = math.dist(a, b); d = ((b[0] - a[0]) / max(far, 1), (b[1] - a[1]) / max(far, 1))
                for k in range(int(far // 300) + 1):
                    p = (a[0] + d[0] * 300 * k, a[1] + d[1] * 300 * k)
                    if math.dist(p, (x, y)) < r + 2000: w = self.free_width(*p, (-d[1], d[0])); without = min(without, w); with_it = min(with_it, self.free_width(*p, (-d[1], d[0]), (x, y, r)))
            rows.append((name, round(away - half - r), with_it, without))
        self.taken = kept; return rows

    def ray(self, o, d, far):
        """(distance, part, normal) of the first surface, or None. d is a unit vector."""
        e, best = [o[k] + d[k] * far for k in range(3)], None
        for p in self.near(o[0], o[1], e[0], e[1]):
            if p["box"][5] < min(o[2], e[2]) or p["box"][2] > max(o[2], e[2]): continue
            for t in self.meshes[p["mesh"]]:
                a, b, c = (apply(p["m"], v) for v in t); u, v = sub(b, a), sub(c, a); h = cross(d, v); det = dot(u, h)
                if abs(det) < 1e-6: continue
                s = sub(o, a); i = dot(s, h) / det
                if not 0 <= i <= 1: continue
                q = cross(s, u); j = dot(d, q) / det
                if j < 0 or i + j > 1: continue
                k = dot(v, q) / det
                if 1 < k < far and (best is None or k < best[0]):
                    n = cross(u, v); m = math.sqrt(dot(n, n)) or 1.0; best = (k, p, tuple(w / m for w in n))
        return best


def crest(triangles, step=60.0):
    """Top of the street wall of a house (front = local +X): [(y, z, x)], one per step along the front."""
    tall = [v[0] for t in triangles for v in t if v[2] > 250]
    if not tall: return []
    front, rows = max(tall), {}
    for t in triangles:
        for p in spread(t, 40, 30):
            if front - 260 < p[0]: k = round(p[1] / step); rows[k] = max(rows.get(k, (-1e9, 0.0)), (p[2], p[0]))
    return [(k * step, *rows[k]) for k in sorted(rows) if rows[k][0] > 250]


def roof_edge(line, count, apart, rng):
    """`count` neighbouring places on the wall top: high, level, not cut by a gap."""
    best = None
    for y0 in [c[0] for c in line]:
        if y0 + (count - 1) * apart > line[-1][0] + 10: break
        row = [min(line, key=lambda c, t=y0 + k * apart: abs(c[0] - t)) for k in range(count)]; z = [c[1] for c in row]
        score = sum(z) / count - 1.6 * (max(z) - min(z)) + rng.uniform(0, 60)
        if best is None or score > best[0]: best = (score, row)
    return best[1] if best else None


def search(rules, city, wish, r, far=2600.0, but=(), high=400.0):
    """Free, level ground of radius r nearest to the wish: (x, y) or None. rules None: roads and squares are fine too (birds)."""
    for ring in range(0, int(far // 200) + 1):
        for k in range(max(1, ring * 6)):
            a = 2 * math.pi * k / max(1, ring * 6); x, y = wish[0] + ring * 200 * math.cos(a), wish[1] + ring * 200 * math.sin(a)
            if (rules and rules.why_not(x, y, r, but)) or city.blocked(x, y, r, high): continue
            z = [city.ground(x + r * math.cos(q), y + r * math.sin(q)) for q in (0, 1.57, 3.14, 4.71)]
            if max(z) - min(z) < 0.44 * r: return x, y            # not on the slope
    return None
