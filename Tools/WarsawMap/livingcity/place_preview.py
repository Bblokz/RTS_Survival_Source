"""Offline test and picture of place.py, without Unreal: the tenements' own plan as boxes with a broken wall top, landmarks as boxes, the terrain's height file.
    python place_preview.py   ->  Saved/Warsaw/livingcity/shots/plan.png"""
import json, math, random, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
ROOT = "D:/UE5Projects/RTS_Survival/"
sys.path.insert(0, ROOT + "Source/Tools/WarsawMap/livingcity")
import place, sites
import importlib.util
_spec = importlib.util.spec_from_file_location("tenement_plan", ROOT + "Saved/Warsaw/tenements/place.py"); place_draft = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(place_draft)      # their file has the same name as ours
GEN = ROOT + "Saved/Warsaw/terrain/gen_r4/"

lay = json.load(open(GEN + "Ger_Warschau_layout.json")); land = lay["landscape"]; H = np.fromfile(GEN + "Ger_Warschau_height.raw", "<u2").reshape(land["verts_y"], land["verts_x"])
def ground(x, y):
    ix = int(min(max((x - land["corner"][0]) / land["quad_cm"], 0), land["verts_x"] - 1)); iy = int(min(max((y - land["corner"][1]) / land["quad_cm"], 0), land["verts_y"] - 1))
    return (float(H[iy, ix]) - 32768) / 128.0 * land.get("scale_z", 100.0) + land.get("z", 0.0)


def wall_box(lo, hi, rng=None):
    """A house as a box; with rng its top is broken in 60 cm steps."""
    x0, y0, z0, x1, y1, z1 = *lo, *hi; quads = [((x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)), ((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)), ((x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1))]
    n = max(1, int((y1 - y0) / 120)) if rng else 1; z = z1
    for k in range(n):
        a, b = y0 + (y1 - y0) * k / n, y0 + (y1 - y0) * (k + 1) / n; z = z1 if not rng else max(z0 + 0.45 * (z1 - z0), min(z1, z + rng.uniform(-160, 160))); quads.append(((x1, a, z0), (x1, b, z0), (x1, b, z), (x1, a, z)))
    return [t for q in quads for t in ((q[0], q[1], q[2]), (q[0], q[2], q[3]))]


def mat(at, z, yaw, s=1.0): c, q = math.cos(math.radians(yaw)) * s, math.sin(math.radians(yaw)) * s; return [[c, -q, 0, at[0]], [q, c, 0, at[1]], [0, 0, s, z]]


ten = place_draft.plan(); parts, meshes, houses, heaps, rng = [], {}, [], [], random.Random(1)
for group, rows, out in (("houses", ten.houses, houses), ("heaps", ten.heaps, heaps)):
    for k, h in enumerate(rows):
        q = ten.kit[group][h["key"]]; b = q.get("bounds") or [-q["depth_x"] / 2, -q["width_y"] / 2, 0, q["depth_x"] / 2, q["width_y"] / 2, q["height"]]; lo, hi = b[:3], b[3:]; name = h["key"]
        if name not in meshes: meshes[name] = wall_box(lo, hi, rng if group == "houses" else None)
        m = mat(h["at"], ground(*h["at"]), h["yaw"], h["scale"]); label = "%s_%03d" % (group, k); parts.append(dict(owner=label, mesh=name, m=m, lo=lo, hi=hi))
        out.append(dict(label=label, mesh=name, at=(*h["at"], ground(*h["at"])), yaw=h["yaw"], height=hi[2], width=hi[1] - lo[1], depth=hi[0] - lo[0], lo=lo, hi=hi, m=m, triangles=meshes[name]))
for k, a in enumerate(q for q in json.load(open(GEN + "Ger_Warschau_dress.json"))["actors"] if q["kind"] == "Wrecks"):
    meshes["Wreck"] = wall_box((-210, -90, 0), (210, 90, 140)); parts.append(dict(owner="CITY_Wrecks_%d" % k, mesh="Wreck", m=mat((a["x"], a["y"]), ground(a["x"], a["y"]), a["yaw"]), lo=(-210, -90, 0), hi=(210, 90, 140)))
for k, b in enumerate(json.load(open(GEN + "Ger_Warschau_dress.json"))["belt"]):
    name = "Belt_" + b[0].split("/")[-1]; meshes[name] = wall_box((-160, -160, 0), (160, 160, 120)); parts.append(dict(owner="BELT_%d" % k, mesh=name, m=mat((b[1], b[2]), ground(b[1], b[2]), b[4], b[5]), lo=(-160, -160, 0), hi=(160, 160, 120)))
for k, b in enumerate(json.load(open(GEN + "Ger_Warschau_dress.json"))["feet"]):
    meshes["Foot"] = wall_box((-160, -160, 0), (160, 160, 40)); parts.append(dict(owner="FOOT_%d" % k, mesh=b[0], m=mat((b[1], b[2]), ground(b[1], b[2]), b[4], b[5]), lo=(-160, -160, 0), hi=(160, 160, 40))); meshes[b[0]] = meshes["Foot"]
for folder in ("pockets", "citadel"):
    for q in next(v for v in [json.load(open(ROOT + "Saved/Warsaw/%s/placement.json" % folder, encoding="utf-8"))] + [None] for v in (v if isinstance(v, list) else [w for w in v.values() if isinstance(w, list)][0],)):
        if str(q.get("label")).startswith(place.OPEN_HOUSES + place.STOVES):
            at = q.get("at") or q.get("location") or [q["x"], q["y"]]; meshes["Other"] = wall_box((-400, -400, 0), (400, 400, 900)); parts.append(dict(owner=q["label"], mesh="Other", m=mat(at, ground(*at[:2]), q.get("yaw", 0)), lo=(-400, -400, 0), hi=(400, 400, 900)))
q = json.load(open(ROOT + "Saved/Warsaw/escarpment/placement_next.json", encoding="utf-8"))
for q in q if isinstance(q, list) else next(w for w in q.values() if isinstance(w, list)):
    if "Slope" in q["label"]: meshes["Slope"] = wall_box((-400, -600, 0), (400, 600, 1100)); parts.append(dict(owner=q["label"], mesh="Slope", m=mat(q["at"], q["at"][2], 90), lo=(-400, -600, 0), hi=(400, 600, 1100)))
L = json.load(open(sites.LAYOUT, encoding="utf-8")); boxes = []
for r in L["regions"]:
    if r["kind"] == "rock" and r.get("look") not in ("ruin_hard", "mound") and r.get("rect"):
        q = r["rect"]; at, size = q["at"], q["size"]; name = "R_" + r["id"]; lo, hi = (-size[0] / 2, -size[1] / 2, 0), (size[0] / 2, size[1] / 2, 900); yaw = q.get("bearing", q.get("yaw", 0)) or 0
        meshes[name] = wall_box(lo, hi); parts.append(dict(owner=r["id"], mesh=name, m=mat(at, ground(*at), yaw), lo=lo, hi=hi)); boxes.append((at, size, yaw))
plan = place.Plan(sites.City(parts, meshes, ground), houses, heaps, {"Brewery": [(-12500, -28900, 3000)], "Power": [(-12700, -3000, 4000), (-12700, -1900, 4000)]}); report = plan.make()
print(json.dumps(report, indent=1)); moved = sorted(((math.dist(o["at"][:2], w[2]), o["label"]) for o in plan.out for w in place.GROUND if w[0] == o["label"]), reverse=True); print("furthest from the wish:", [(round(a), b) for a, b in moved[:10]])

S = 40.0; W, HH = int(75000 / S), int(62000 / S); img = Image.new("RGB", (W, HH), (34, 36, 34)); d = ImageDraw.Draw(img); px = lambda x, y: ((y + 37500) / S, (31000 - x) / S)      # north up, east right
font = ImageFont.truetype("C:/Windows/Fonts/arial.ttf", 15)
def disc(x, y, r, **k): u, v = px(x, y); d.ellipse((u - r / S, v - r / S, u + r / S, v + r / S), **k)
for _n, half, pts in plan.rules.ways: d.line([px(*p) for p in pts], fill=(74, 72, 66), width=max(2, int(2 * half / S)))
for p in parts:
    c = [px(*sites.apply(p["m"], (x, y, 0))[:2]) for x, y in ((p["lo"][0], p["lo"][1]), (p["hi"][0], p["lo"][1]), (p["hi"][0], p["hi"][1]), (p["lo"][0], p["hi"][1]))]; d.polygon(c, fill=(98, 84, 70) if p["owner"].startswith("houses") else (120, 110, 100) if not p["owner"].startswith("heaps") else (64, 58, 50))
for x, y, r, _n in plan.rules.circles: disc(x, y, r, outline=(60, 90, 120))
for o in plan.out:
    x, y = o["at"][:2]; bp = o["bp"]
    if bp in ("ATM:Fire",): disc(x, y, 330, fill=(255, 120, 20))
    elif bp.startswith("ATM:Smoulder"): disc(x, y, {"Wisp": 200, "Shell": 380, "Heavy": 620, "Dark": 520}[bp.rsplit("_", 1)[1]], outline=(200, 200, 200), width=3)
    elif bp.startswith("ATM:Chimney"): disc(x, y, 160, fill=(170, 170, 170))
    elif not bp.startswith("ATM:"):
        colour = (120, 200, 90) if "Field" in bp else (110, 190, 255) if any(q in bp for q in ("Flock", "Roost", "Coo", "Gull")) else (250, 230, 90); disc(x, y, 230, fill=colour); u, v = px(x, y); d.text((u + 7, v - 8), o["label"], fill=colour, font=font)
        if o.get("flock"): a, b = o["flock"]["half"]; u0, v0 = px(x + a, y - b); u1, v1 = px(x - a, y + b); d.ellipse((u0, v0, u1, v1), outline=(70, 120, 170))
img.save(place.SAVED + "shots/plan.png"); json.dump(dict(report, actors=plan.out), open(place.SAVED + "plan_offline.json", "w"), indent=1)
