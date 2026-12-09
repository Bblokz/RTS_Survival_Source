"""Offline geometry for the Field_BerlinKanal rail work (no unreal import): the yard ladder (two switches joining both
sidings to the main line at their town-side ends) and the level crossings. World cm, UE axes.

Frame: s along the main line towards the yard (east), n to its left (north, +y side). Main line west straight:
(12000,-27500) -> (33900,-30500)."""
import array, json, math

SAVED = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/"
RAIL = SAVED + "rail/"
O = (12000.0, -27500.0)
_d = (33900.0 - 12000.0, -30500.0 + 27500.0)
_l = math.hypot(*_d)
U = (_d[0] / _l, _d[1] / _l)          # along the main line, east
N = (-U[1], U[0])                       # left of it: north (+y)
MAIN_YAW = math.degrees(math.atan2(U[1], U[0]))


class Raster:
    def __init__(self, path=SAVED + "terrain/BKU_height.raw"):
        with open(path, "rb") as h:
            self.a = array.array("H", h.read())
        self.v = 883

    def z(self, x, y):
        fx = min(max((x + 44100.0) / 100.0, 0.0), self.v - 1.001)
        fy = min(max((y + 44100.0) / 100.0, 0.0), self.v - 1.001)
        i, j = int(fx), int(fy)
        tx, ty = fx - i, fy - j
        h = lambda ii, jj: (self.a[jj * self.v + ii] - 32768.0) * 100.0 / 128.0
        return (h(i, j) * (1 - tx) * (1 - ty) + h(i + 1, j) * tx * (1 - ty) + h(i, j + 1) * (1 - tx) * ty +
                h(i + 1, j + 1) * tx * ty)


def world(s, n):
    return (O[0] + s * U[0] + n * N[0], O[1] + s * U[1] + n * N[1])


def local(x, y):
    dx, dy = x - O[0], y - O[1]
    return (dx * U[0] + dy * U[1], dx * N[0] + dy * N[1])


def arc(p, h, R, dh, step=50.0):
    """points along a circular arc from p (s,n) heading h (rad, in the s/n frame), turning by dh (rad, + = left)
    with radius R; returns [(s, n, heading)], first point excluded."""
    out = []
    L = abs(dh) * R
    k = max(1, int(L / step))
    sgn = 1.0 if dh > 0 else -1.0
    cx, cy = p[0] - sgn * R * math.sin(h), p[1] + sgn * R * math.cos(h)   # centre to the turning side
    for i in range(1, k + 1):
        hh = h + dh * i / k
        out.append((cx + sgn * R * math.sin(hh), cy - sgn * R * math.cos(hh), hh))
    return out


def straight(p, h, L, step=50.0):
    k = max(1, int(L / step))
    return [(p[0] + math.cos(h) * L * i / k, p[1] + math.sin(h) * L * i / k, h) for i in range(1, k + 1)]


def ladder(phi_deg, R, q1, q2, a1=0.0, a2=0.0):
    """q1, q2 = (s, n) where the curves meet siding 1 / 2 (heading a1 / a2 rad, ~parallel to the main).
    Returns dict with the switch points and three centrelines (lists of (s, n, heading)):
      lead   main -> diagonal -> siding 2 (T1 on the main, the long track)
      branch from T2 on the diagonal -> siding 1
    Solves T1 so the siding-1 curve ends exactly at q1; q2 then fixes how far the diagonal runs, and the curve into
    siding 2 ends on the siding-2 line (its s position is reported, the caller trims/extends siding 2 to match)."""
    phi = math.radians(phi_deg)
    # siding-1 curve: from heading phi to a1, turning right, ending at q1
    s_c1 = q1[0] - R * (math.sin(phi) - math.sin(a1))
    n_c1 = q1[1] - R * (math.cos(a1) - math.cos(phi))
    # diagonal line through (s_c1, n_c1) at slope tan(phi); T1 arc ends at (sT + R sin phi, R(1 - cos phi))
    nA = R * (1.0 - math.cos(phi))
    sA = s_c1 - (n_c1 - nA) / math.tan(phi)
    sT = sA - R * math.sin(phi)
    # siding-2 curve starts on the diagonal where it then ends at n = q2[1]
    n_c2 = q2[1] - R * (math.cos(a2) - math.cos(phi))
    s_c2 = s_c1 + (n_c2 - n_c1) / math.tan(phi)
    s_q2 = s_c2 + R * (math.sin(phi) - math.sin(a2))
    lead = [(sT, 0.0, 0.0)]
    lead += arc(lead[-1], 0.0, R, phi)
    lead += straight(lead[-1], phi, math.hypot(s_c2 - lead[-1][0], n_c2 - lead[-1][1]))
    lead += arc(lead[-1], phi, R, -(phi - a2))
    branch = [(s_c1, n_c1, phi)]
    branch += arc(branch[-1], phi, R, -(phi - a1))
    return {"T1": (sT, 0.0), "T2": (s_c1, n_c1), "q1": branch[-1][:2], "q2": lead[-1][:2], "s_q2": s_q2,
            "lead": lead, "branch": branch}


def clearance(line, actors, half=420.0, skip=("BKU_Rails", "Decal", "BKU_R5_Decal", "BKU_P4_Decal", "NavBlock")):
    """actors whose footprint (bounds box, rotated as AABB) comes within `half` cm of the centreline."""
    hits = []
    pts = [world(p[0], p[1]) for p in line]
    for e in actors:
        lab, cls, x, y, z, ox, oy, ex, ey, yaw = e
        if any(k in lab for k in skip) or cls == "DecalActor":
            continue
        best = min(math.hypot(max(abs(px - ox) - ex, 0.0), max(abs(py - oy) - ey, 0.0)) for px, py in pts[::4])
        if best < half:
            hits.append((round(best), lab, round(x), round(y)))
    return sorted(hits)


# ================================================================================================ ladder + bed (r15)
MAIN_BED = 400.0          # main line bed z on the embankment crest (panel pivot 365 + 35)
RAIL_N = 12.0             # rail centre sits 12 cm left of the layout polyline (mesh bbox centre is off-axis)
A1, A2 = math.radians(0.51), math.radians(0.47)
S1_LINE = ((14028.0, 2224.0), A1)      # siding lines in the frame: a point (s, n) and heading
S2_LINE = ((14658.0, 3522.0), A2)


def on_line(line, s):
    (s0, n0), a = line
    return (s, n0 + (s - s0) * math.tan(a))


def ramp(s, s0, s1, z0, z1, ease=2500.0):
    """z along the main-line coordinate s: z0 until s0, a straight grade with eased ends, z1 from s1."""
    if s <= s0:
        return z0
    if s >= s1:
        return z1
    L = s1 - s0
    e = min(ease, L / 2.0)
    k = 1.0 / (L - e)                      # slope of the straight part, normalised (area of the trapezoid = 1)
    if s - s0 < e:
        u = s - s0
        f = k * u * u / (2.0 * e)
    elif s1 - s < e:
        u = s1 - s
        f = 1.0 - k * u * u / (2.0 * e)
    else:
        f = k * (e / 2.0 + (s - s0 - e))
    return z0 + (z1 - z0) * f


def solve(phi, R, q1s, flat=2000.0, ras=None):
    q1 = on_line(S1_LINE, q1s)
    q2n = on_line(S2_LINE, q1s + 3000.0)[1]
    g = ladder(phi, R, q1, (0.0, q2n), A1, A2)
    for k in ("lead", "branch"):                      # every track's rails sit RAIL_N left of its layout line
        g[k] = [(p[0], p[1] + RAIL_N, p[2]) for p in g[k]]
    ras = ras or Raster()
    s0 = g["T1"][0] + flat
    s1 = g["branch"][-1][0] - 300.0
    zg = ras.z(*world(*g["branch"][-1][:2]))
    zf = lambda s_: ramp(s_, s0, s1, MAIN_BED, zg, ease=1500.0)
    g["lead3"] = [(p[0], p[1], zf(p[0]), p[2]) for p in g["lead"]]
    g["branch3"] = [(p[0], p[1], zf(p[0]), p[2]) for p in g["branch"]]
    g["zg"] = zg
    g["ramp"] = (s0, s1)

    def grade(line):
        best, j = 0.0, 0
        for i in range(len(line)):
            while j < len(line) - 1 and math.hypot(line[j][0] - line[i][0], line[j][1] - line[i][1]) < 500.0:
                j += 1
            dd = math.hypot(line[j][0] - line[i][0], line[j][1] - line[i][1])
            if dd >= 490.0:
                best = max(best, abs(line[j][2] - line[i][2]) / dd)
        return best
    g["grade_max"] = max(grade(g["lead3"]), grade(g["branch3"]))
    g["params"] = dict(phi=phi, R=R, q1s=q1s, flat=flat)
    return g


# flat 38 m: the lead stays on the embankment crest until it is ~5 m off the main line (the crest within 5 m of the
# main is protected terrain; descending earlier buried the lead's ballast there)
CHOICE = dict(phi=18, R=15000, q1s=12500, flat=3800.0)
TROUGH_CM = 12.0          # the ground under the new tracks' ballast sits this much lower than the bed: the ballast top
                          # is only 0.4 cm over the ground on a flat panel, and landscape LOD smoothing on the ramp's
                          # cut/fill bench would swallow it
YARD_FILE = RAIL + "yard_r15.json"
# the sidings as they were before this round: bku_r6_gen protects these (not the new ones) while it rebuilds the hill
# and the ruin mounds, so a rebuild reproduces the terrain this round's bed was cut into
SIDINGS_PRE_R15 = [[[33800.0, -28000.0], [30500.0, -27750.0], [26200.0, -27200.0]],
                   [[33800.0, -26700.0], [30500.0, -26450.0], [27000.0, -26000.0]]]


def write_yard():
    """world-space centrelines (x, y, bed z, yaw deg) for the lead (main -> siding 2) and the branch (lead -> siding 1),
    the switch points, and the new siding polylines (layout convention: the layout line, rails 12 cm to its left)."""
    g = solve(**CHOICE)
    def w(line):
        out = []
        for p in line:
            x, y = world(p[0], p[1])
            yaw = MAIN_YAW + math.degrees(p[3])
            out.append([round(x, 2), round(y, 2), round(p[2], 2), round(yaw, 4)])
        return out
    lead, branch = w(g["lead3"]), w(g["branch3"])
    # new sidings: start where the curves end (back on the layout line: undo RAIL_N), keep the old kinks/ends
    def lay(p, yaw):
        r = math.radians(yaw + 90.0)
        return [round(p[0] - RAIL_N * math.cos(r), 1), round(p[1] - RAIL_N * math.sin(r), 1)]
    sid1 = [lay(branch[-1], branch[-1][3]), [26200.0, -27200.0], [30500.0, -27750.0], [33800.0, -28000.0]]
    sid2 = [lay(lead[-1], lead[-1][3]), [30500.0, -26450.0], [33800.0, -26700.0]]
    T1 = world(*g["T1"]); T2 = world(g["T2"][0], g["T2"][1] + RAIL_N)
    out = {"choice": CHOICE, "main_yaw": MAIN_YAW, "main_bed": MAIN_BED, "rail_n": RAIL_N,
           "T1": [round(T1[0], 1), round(T1[1] + 0, 1)], "T2": [round(T2[0], 1), round(T2[1], 1)],
           "T1_s": g["T1"][0], "ramp_s": g["ramp"], "zg": g["zg"], "grade_max": g["grade_max"],
           "lead": lead, "branch": branch, "sidings": [sid1, sid2],
           "frame": {"O": O, "U": U, "N": N}}
    json.dump(out, open(YARD_FILE, "w"), indent=0)
    return out


def write_terrain():
    """offline: the new tracks' bed into terrain/BKU_height.raw, their corridors into r6/protect_extra.json."""
    import os
    import bku_r6_gen as G
    yard = json.load(open(YARD_FILE))
    extra_f = G.R6 + "protect_extra.json"
    extra = json.load(open(extra_f)) if os.path.exists(extra_f) else []
    extra = [e for e in extra if not str(e.get("name", "")).startswith("r15_")]
    json.dump(extra, open(extra_f, "w"), indent=1)          # protected() must not see our own corridors
    keep = G.protected()
    base = RAIL + "BKU_height_pre_r15.raw"          # always from the pre-round-15 terrain: re-runnable
    Z = G.load_heights(base if os.path.exists(base) else G.TERRAIN + "BKU_height.raw")
    Zn, rep = yard_bed(Z, yard, keep)
    G.save_heights(Zn, G.TERRAIN + "BKU_height.raw")
    extra = [e for e in extra if not str(e.get("name", "")).startswith("r15_")] + corridors()
    json.dump(extra, open(extra_f, "w"), indent=1)
    return rep


# ================================================================================================ level crossings (r15)
CROSS_FILE = RAIL + "crossings_r15.json"
# lane name -> (cm the lane runs on past the rail centreline, optional bend points after the crossing)
CROSS_LANES = {"SideS": (1300.0, None),
               "SideN2": (1500.0, None),
               # QuayN would cross 2.5 m from the canal's east quay wall: its last bend swings it ~4 m east first,
               # so it crosses square and keeps 4.5 m off the wall, then runs on south-south-east
               "QuayN": (1500.0, {"tail": [(4700.0, -25900.0), (4700.0, -27300.0), (4840.0, -28050.0)]})}


def _seg_x(p1, p2, q1, q2):
    d1 = (p2[0] - p1[0], p2[1] - p1[1]); d2 = (q2[0] - q1[0], q2[1] - q1[1])
    den = d1[0] * d2[1] - d1[1] * d2[0]
    if abs(den) < 1e-9:
        return None
    t = ((q1[0] - p1[0]) * d2[1] - (q1[1] - p1[1]) * d2[0]) / den
    u = ((q1[0] - p1[0]) * d1[1] - (q1[1] - p1[1]) * d1[0]) / den
    return (t, u) if -1e-6 <= u <= 1 + 1e-6 else None


def crossings(lanes_in):
    """extend the three lanes over the freight line (unless already done) and describe each crossing: point on the
    rails' centre, rail yaw, lane yaw, lane width/offset. Returns (lanes_out, crossings)."""
    lay = json.load(open(SAVED + "terrain/BKU_layout.json"))
    rail = [tuple(p) for p in lay["rail_line"]]
    out, cx = [], []
    for ln in lanes_in:
        ln = dict(ln)
        if ln["name"] in CROSS_LANES:
            past, bend = CROSS_LANES[ln["name"]]
            pts = [tuple(p) for p in ln["points"]]
            if not ln.get("r15_extended"):
                if bend:  # explicit tail: replaces the lane's last point, runs over the rail on its own
                    pts = pts[:-1] + list(bend["tail"])
            if not ln.get("r15_extended") and not bend:
                a, b = pts[-2], pts[-1]
                hit = None
                for r1, r2 in zip(rail[:-1], rail[1:]):
                    h = _seg_x(a, (a[0] + (b[0] - a[0]) * 10.0, a[1] + (b[1] - a[1]) * 10.0), r1, r2)
                    if h and h[0] > 0:
                        hit = (a[0] + (b[0] - a[0]) * 10.0 * h[0], a[1] + (b[1] - a[1]) * 10.0 * h[0])
                dx, dy = b[0] - a[0], b[1] - a[1]
                n = math.hypot(dx, dy); dx, dy = dx / n, dy / n
                c = hit
                pts = pts[:-1] if math.hypot(b[0] - c[0], b[1] - c[1]) < 600.0 else pts
                pts += [(c[0] - 700.0 * dx, c[1] - 700.0 * dy)] if math.hypot(pts[-1][0] - c[0], pts[-1][1] - c[1]) > 900 else []
                pts += [(c[0], c[1])]
                pts += [(c[0] + past * 0.5 * dx, c[1] + past * 0.5 * dy), (c[0] + past * dx, c[1] + past * dy)]
            if not ln.get("r15_extended"):
                ln["points"] = [[round(p[0], 1), round(p[1], 1)] for p in pts]
                ln["r15_extended"] = True
            # describe the crossing from the (extended) lane
            pts = [tuple(p) for p in ln["points"]]
            for i, (a, b) in enumerate(zip(pts[:-1], pts[1:])):
                for r1, r2 in zip(rail[:-1], rail[1:]):
                    h = _seg_x(a, b, r1, r2)
                    if h and 0.0 <= h[0] <= 1.0:
                        c = (a[0] + (b[0] - a[0]) * h[0], a[1] + (b[1] - a[1]) * h[0])
                        e = (r1, r2) if r1[0] > r2[0] else (r2, r1)
                        ry_ = math.degrees(math.atan2(e[0][1] - e[1][1], e[0][0] - e[1][0]))    # rail heading east
                        ly_ = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
                        # the rails' centre sits RAIL_N left of the layout line, looking east
                        rr = math.radians(ry_ + 90.0)
                        cc = (c[0] + RAIL_N * math.cos(rr), c[1] + RAIL_N * math.sin(rr))
                        cx.append({"lane": ln["name"], "kind": ln["kind"], "width": ln["width"], "offset": ln.get("offset", 20.0),
                                   "x": round(cc[0], 1), "y": round(cc[1], 1), "rail_yaw": round(ry_, 3), "lane_yaw": round(ly_, 3)})
        out.append(ln)
    return out, cx


# ================================================================================================ terrain bed (r15)
def yard_bed(Z, yard=None, keep=None):
    """Z: (883, 883) heights cm, Z[j, i] at x = -44100 + 100 i, y = -44100 + 100 j. The two new tracks get a bed at their
    profile within 4.7 m of the centre (the panels' ballast), side slopes 1:1.6 in fill and 1:1 in cut; the freight line's
    own embankment is never cut into, and protected vertices (roads, lanes, canal) are left alone.
    Returns (Z', report)."""
    import numpy as np
    yard = yard or json.load(open(YARD_FILE))
    V = Z.shape[0]
    gx = -44100.0 + np.arange(V) * 100.0
    X, Yg = np.meshgrid(gx, gx)
    pts = np.asarray([p[:3] for p in yard["lead"] + yard["branch"]], float)
    xmin, xmax = pts[:, 0].min() - 2500, pts[:, 0].max() + 2500
    ymin, ymax = pts[:, 1].min() - 2500, pts[:, 1].max() + 2500
    i0, i1 = int((xmin + 44100) / 100), int((xmax + 44100) / 100) + 1
    j0, j1 = int((ymin + 44100) / 100), int((ymax + 44100) / 100) + 1
    sub = (slice(j0, j1), slice(i0, i1))
    xs, ys, z0 = X[sub], Yg[sub], Z[sub]
    # nearest centreline sample (samples every ~50 cm) and its bed
    from scipy.spatial import cKDTree
    tree = cKDTree(pts[:, :2])
    d, k = tree.query(np.stack([xs.ravel(), ys.ravel()], -1))
    d = d.reshape(xs.shape); zb = pts[k, 2].reshape(xs.shape)
    e = np.maximum(d - 470.0, 0.0)
    t = np.clip((d - 420.0) / 50.0, 0.0, 1.0)
    zt = zb - TROUGH_CM * (1.0 - t * t * (3.0 - 2.0 * t))
    zn = np.clip(z0, zt - e / 1.6, zt + e / 1.0)
    # never cut the freight line's own embankment: main bed 400 at the crest, 1:1.6 slopes
    U_, N_ = yard["frame"]["U"], yard["frame"]["N"]
    O_ = yard["frame"]["O"]
    nm = np.abs((xs - O_[0]) * N_[0] + (ys - O_[1]) * N_[1] - RAIL_N)
    emb = MAIN_BED - np.maximum(nm - 470.0, 0.0) / 1.6
    zn = np.maximum(zn, np.minimum(z0, emb))
    if keep is not None:
        zn = np.where(keep[sub], z0, zn)
    out = Z.copy()
    out[sub] = zn
    dz = out - Z
    rep = {"cells_changed": int((np.abs(dz) > 1.0).sum()), "fill_max": round(float(dz.max()), 1),
           "cut_max": round(float(-dz.min()), 1)}
    if keep is not None:
        rep["protected_changed"] = int((np.abs(dz) > 1.0)[keep].sum())
    return out, rep


def corridors():
    """protect_extra.json entries for the new tracks (bku_r6_gen.protected keeps their bed on any regeneration)."""
    y = json.load(open(YARD_FILE))
    return [{"name": "r15_yard_lead", "points": [p[:2] for p in y["lead"][::6]] + [y["lead"][-1][:2]], "half": 520.0},
            {"name": "r15_yard_branch", "points": [p[:2] for p in y["branch"][::6]] + [y["branch"][-1][:2]], "half": 520.0}]


if __name__ == "__main__" and len(__import__("sys").argv) > 1 and __import__("sys").argv[1] == "terrain":
    print("terrain", write_terrain())
elif __name__ == "__main__":
    y = write_yard()
    print("yard", y["T1"], y["T2"], "lead", len(y["lead"]), "branch", len(y["branch"]), "grade", round(y["grade_max"] * 100, 1),
          "sid1", y["sidings"][0][0], "sid2", y["sidings"][1][0])
