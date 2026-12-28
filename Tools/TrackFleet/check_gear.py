"""python check_gear.py <Gear> : checks gears/<Gear>/gear.json and link.json against the old mesh. Exit code 0 = no FAIL."""
import json
import math
import sys
import gear_path

RESULTS = []


def rule(ok, name, text, level="FAIL"):
    reason = spec.get("accept", {}).get(name)
    if not ok and reason:
        level, text = "SKIP", text + " | accepted: " + reason
    RESULTS.append(ok or level != "FAIL")
    print("%-4s %-22s %s" % ("ok" if ok else level, name, text))


def old_mesh(path):
    return json.load(open(gear_path.DATA + "old/%s.json" % path.split("/")[-1]))


def belts(spec, d):
    """Corners of the old belt per side, without the engine's placeholder triangles in the middle of the vehicle."""
    out = {"left": [], "right": []}
    for tri, slot in zip(d["tris"], d["slots"]):
        pts = [d["points"][v] for v in tri]
        for side, middle in spec["track_y"].items():
            if slot in spec["track_slots"].values() and all(abs(p[1] - middle) < spec["half_width"] + 6 for p in pts):
                if not any(d["bone_names"][d["bone"][v]] in AXLE_BONES for v in tri):
                    out[side].append(pts)
    return out


def rim_profile(spec, d, side):
    """Per axle bone: {y across the track, rounded: largest radius there}."""
    sign, middle = (1 if side == "right" else -1), spec["track_y"][side]
    known, wanted = gear_path.facts(spec["meshes"][0])["axles"], {a[side]: a for a in spec["axles"]}
    out = {b: {} for b in wanted}
    for tri in d["tris"]:
        bone = d["bone_names"][d["bone"][tri[0]]]
        if bone not in wanted:
            continue
        at, pts = known[bone]["at"], [d["points"][v] for v in tri]
        for i in range(3):
            a, b = pts[i], pts[(i + 1) % 3]
            steps = max(1, int(abs(b[1] - a[1]) * 2))
            for k in range(steps + 1):
                p = [a[j] + (b[j] - a[j]) * k / steps for j in range(3)]
                y = round((p[1] - middle) * sign)
                out[bone][y] = max(out[bone].get(y, 0), math.hypot(p[0] - at[0], p[2] - at[2]))
    return out


def distance_to(points, x, z):
    best = 1e9
    for a, b in zip(points, points[1:]):
        dx, dz = b[0] - a[0], b[1] - a[1]
        t = max(0, min(1, ((x - a[0]) * dx + (z - a[1]) * dz) / max(1e-9, dx * dx + dz * dz)))
        best = min(best, math.hypot(x - a[0] - dx * t, z - a[1] - dz * t))
    return best


gear = sys.argv[1]
spec = gear_path.load(gear)
d = old_mesh(spec["meshes"][0])
facts = gear_path.facts(spec["meshes"][0])
AXLE_BONES = set(facts["axles"])
half = spec["track_thickness"] / 2

# ---- the axles
roles = [a["role"] for a in spec["axles"]]
order = "".join({"Road": "l", "End": "l", "Steered": "s", "ReturnRoller": "u"}[r] for r in roles)
rule("sl" not in order and "ul" not in order and "us" not in order, "axle order", "lower run front to back, steered, return rollers: " + order)
n = order.count("l")
rule(roles[0] == roles[n - 1] == "End", "ends", "first and last wheel of the lower run are End")
xs = [facts["axles"][a["left"]]["at"][0] for a in spec["axles"][:n]]
rule(all(p > q for p, q in zip(xs, xs[1:])), "front to back", str([round(x) for x in xs]))
rule(n + order.count("s") <= 16, "ground wheels", "%d per side (16 at most)" % (n + order.count("s")))
for a in spec["axles"]:
    l, r = facts["axles"][a["left"]]["at"], facts["axles"][a["right"]]["at"]
    ok = l[1] < 1 and r[1] > -1 and abs(l[0] - r[0]) < 6 and abs(l[2] - r[2]) < 4
    if not ok:
        rule(False, "pair", "%s %s / %s %s: left must be at -Y, right at +Y, at the same x and z" % (a["left"], l, a["right"], r))
free = AXLE_BONES - {a[s] for a in spec["axles"] for s in ("left", "right")}
rule(free == set(spec.get("free_bones", [])), "all wheels used", "not in the axles: %s (name them in free_bones if that is right)" % sorted(free))
slots = spec["track_slots"]
rule(set(slots) == {"left", "right"} and slots["left"] != slots["right"], "track slots", str({s: facts["slots"][i] for s, i in slots.items()}))

# ---- the loop around the wheels
old = belts(spec, d)
lengths = {}
for side in ("left", "right"):
    points = gear_path.loop(gear_path.circles(spec, side), spec["upper_run_sag"])
    lengths[side] = sum(math.dist(a, b) for a, b in zip(points, points[1:]))
    ys = [p[1] for t in old[side] for p in t]
    if not ys:
        rule(False, "old belt " + side, "found no old belt at track_y with these track_slots")
        continue
    middle, width = (min(ys) + max(ys)) / 2, (max(ys) - min(ys)) / 2
    rule(abs(middle - spec["track_y"][side]) < 1 and abs(width - spec["half_width"]) < 1.5, "belt place " + side,
         "old belt y %.1f half width %.1f, yours %.1f / %.1f" % (middle, width, spec["track_y"][side], spec["half_width"]))
    off = sorted(((max(0, distance_to(points, p[0], p[2]) - half), round(p[0]), round(p[2])) for t in old[side] for p in t))
    mean, p90 = sum(o[0] for o in off) / len(off), off[int(len(off) * 0.9)]
    rule(mean < 3.5 and p90[0] < 9, "follows old belt " + side, "old corners outside the new track: average %.1f cm, 90 %% under %.1f cm, worst %.1f cm at x %d z %d" % (mean, p90[0], *off[-1]))
    lowest = min(p[2] for t in old[side] for p in t)
    print("     %-22s track underside at z %.1f, old belt %.1f" % ("ground " + side, min(p[1] for p in points) - half, lowest))
    if side == "left":
        profile = rim_profile(spec, d, side)
        for a in spec["axles"]:
            rim = max(profile[a["left"]].values())
            low, high = {"Road": (1.2, 0.6), "ReturnRoller": (1.0, 0.6), "Steered": (1.0, 0.6), "End": (9.0, 0.6)}[a["role"]]
            rule(rim - low <= a["radius"] <= rim + high, "radius " + a["left"], "%.1f for a wheel of %.1f (%s)" % (a["radius"], rim, a["role"]))
            if a["role"] != "Steered":
                x, z = facts["axles"][a["left"]]["at"][0::2]
                room = distance_to(points, x, z) - half - a["radius"]
                rule(room > -1.0, "clear of " + a["left"], "%.1f cm between track and wheel" % room) if room <= -1.0 else None
pitch = lengths["left"] / spec["links_per_side"]
rule(abs(lengths["left"] - lengths["right"]) < 0.01 * lengths["left"], "same length", "left %.1f, right %.1f" % (lengths["left"], lengths["right"]))
rule(40 <= spec["links_per_side"] <= 110 and 8 <= pitch <= 27, "links", "%d per side of %.2f cm; real: %s" % (spec["links_per_side"], pitch, spec.get("real_track")))
rule(6 <= spec["max_compression"] <= 16 and 4 <= spec["max_droop"] <= 9.8, "travel", "up %.1f, down %.1f" % (spec["max_compression"], spec["max_droop"]))
roof = spec.get("roof")
print("     %-22s %s" % ("room above wheels", roof or "roof not set"))

# ---- the link
try:
    links = gear_path.link_shapes(gear, spec)
except FileNotFoundError:
    rule(False, "link.json", "missing")
    sys.exit(1)
per_link = sum(len(l["triangles"]) for l in links) / len(links)
rule(20 <= per_link <= 160, "triangles", "%.0f per link, %d per vehicle" % (per_link, 2 * per_link * spec["links_per_side"]))
rule(len(links) == 1 or spec["links_per_side"] % 2 == 0, "links take turns", "%d shapes for %d links" % (len(links), spec["links_per_side"]))
for link in links:
    pts, tris = link["points"], link["triangles"]
    rule(len(pts) == len(link["normals"]) == len(link["uvs"]), "corners", str(len(pts)))
    span = [(min(p[i] for p in pts), max(p[i] for p in pts)) for i in range(3)]
    rule(-pitch / 2 - 1.6 <= span[0][0] <= -pitch / 2 + 0.6 and pitch / 2 - 0.6 <= span[0][1] <= pitch / 2 + 1.6, "length", "x %.2f..%.2f for a pitch of %.2f" % (*span[0], pitch))
    rule(abs(span[1][0] + spec["half_width"]) < 0.8 and abs(span[1][1] - spec["half_width"]) < 0.8, "width", "y %.1f..%.1f, half width %.1f" % (*span[1], spec["half_width"]))
    rule(abs(span[2][1] - half) < 0.15, "ground side", "highest z %.2f, must be track_thickness / 2 = %.2f" % (span[2][1], half))
    bad = small = 0
    for t, tri in enumerate(tris):
        a, b, c = (pts[v] for v in tri)
        e, f = [q - p for p, q in zip(a, b)], [q - p for p, q in zip(a, c)]
        m = (e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0])
        small += math.sqrt(sum(k * k for k in m)) < 0.01
        bad += any(sum(k * q for k, q in zip(m, link["normals"][v])) <= 0 for v in tri)
    rule(bad == 0 and small == 0, "outside faces out", "%d triangles against their normal, %d without area" % (bad, small))
    volume = sum(sum(x * y for x, y in zip(pts[t[0]], (pts[t[1]][1] * pts[t[2]][2] - pts[t[1]][2] * pts[t[2]][1], pts[t[1]][2] * pts[t[2]][0] - pts[t[1]][0] * pts[t[2]][2], pts[t[1]][0] * pts[t[2]][1] - pts[t[1]][1] * pts[t[2]][0]))) for t in tris) / 6
    rule(volume > 0, "volume", "%.0f cm3 (negative = inside out)" % volume)
    uvs = link["uvs"]
    rule(all(0 <= q[0] <= 1 and 0 <= q[1] <= 1 for q in uvs), "texture places", "u %.3f..%.3f v %.3f..%.3f" % (min(q[0] for q in uvs), max(q[0] for q in uvs), min(q[1] for q in uvs), max(q[1] for q in uvs)))
pts = [p for link in links for p in link["points"]]
profile = rim_profile(spec, d, "right")
hits = {}
for p in pts:
    if p[2] < -half - 0.3:
        for a in spec["axles"]:
            if a["role"] != "Steered":
                rim = profile[a["right"]].get(round(p[1]), 0)
                into = -p[2] - half - (a["radius"] - rim)
                if into > 0.8:
                    hits[a["right"]] = max(hits.get(a["right"], (0, 0)), (round(into, 1), round(p[1], 1)))
road = {b: h for b, h in hits.items() if next(a for a in spec["axles"] if a["right"] == b)["role"] != "End"}
rule(not road, "teeth miss the wheels", "wheel: (cm deep, at y) %s" % road, "WARN")
ends = {b: h for b, h in hits.items() if b not in road}
print("     %-22s %s" % ("teeth in end wheels", ends or "none"))
sys.exit(0 if all(RESULTS) else 1)
