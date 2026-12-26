"""Writes Saved/Warsaw/citadel/placement.json from MapDesigner/Warsaw/warsaw_C.layout.json and checks the ring.

    python make_placement.py            (after gen_citadel.py: reads its citadel_kit.json)
Check: every piece end meets its neighbour, and the navigation boxes overlap by a metre or more at every joint.
"""
import json
import math
import os
import sys

ROOT = "D:/UE5Projects/RTS_Survival/"
KIT = json.load(open("D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawCitadel/citadel_kit.json"))["meshes"]
LAYOUT = json.load(open(ROOT + "MapDesigner/Warsaw/warsaw_C.layout.json"))
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Citadel/Blueprints/BP_WAR_CIT_"
BARR = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/Barricades/BP_Military_Dest_"
CENTRE, Z = (19500.0, -17000.0), 1200.0
AXES = [306, 18, 90, 162, 234]
CURTAIN = 4085.4                                        # checked against the layout below
GATE_CURTAIN, WAY_CURTAIN = 342, 126                    # outward bearings of the curtains with an opening
MITER_L, MITER_S = 56.199, 54.076                       # printed by gen_citadel.py
actors, ring = [], []


def find_line(o, name):
    if isinstance(o, dict):
        if name in (o.get("id"), o.get("name")) and any(k in o for k in ("points", "pts")):
            return o.get("points") or o.get("pts")
        o = list(o.values())
    if isinstance(o, list):
        for v in o:
            r = find_line(v, name)
            if r:
                return r


def polar(b, r, t=0.0):
    a = math.radians(b)
    return CENTRE[0] + r * math.cos(a) - t * math.sin(a), CENTRE[1] + r * math.sin(a) + t * math.cos(a)


def put(label, cls, x, y, yaw, z=0.0, tags=(), scale=(1, 1, 1), props=None, ground=False):
    actors.append(dict(label="WAR_CIT_" + label, **{"class": cls if cls.startswith("/") else HOME + cls}, at=[round(x, 2), round(y, 2), round(Z + z, 2)],
                       yaw=round((yaw + 180) % 360 - 180, 3), scale=list(scale), ground=ground, tags=list(tags), props=props or {}))
    return actors[-1]


line = [tuple(p[:2]) for p in find_line(LAYOUT, "fort_wall")]
curtains = {}
for i, b in enumerate(AXES):
    n = AXES.index(b) + 1
    corner = {}
    for name, da, r, dy in (("ReentrantL", -15, 5700, -MITER_L), ("ShoulderL", -9, 7100, -MITER_S), ("Salient", 0, 7700, 0),
                            ("ShoulderR", 9, 7100, MITER_S), ("ReentrantR", 15, 5700, MITER_L)):
        x, y = polar(b + da, r)
        off = min(math.hypot(x - p[0], y - p[1]) for p in line)
        if off > 1.5:
            sys.exit("%s of bastion %d is %.1f cm off the layout line" % (name, b, off))
        cls = "Salient_Broken" if name == "Salient" and b in (162, 234) else name
        ring.append(put("B%d_%s" % (n, name), cls, x, y, b + dy))
    out = b + 36                                         # curtain between this bastion and the next
    ap = 5700 * math.cos(math.radians(21))
    at = lambda t: polar(out, ap, t)
    if out % 360 == GATE_CURTAIN:
        ring.append(put("C%d_1" % n, "Curtain_Half", *at(-1250), out))
        ring.append(put("MainGate", "MainGate", *at(0), out, tags=["WAR_MainGate"]))
        ring.append(put("C%d_2" % n, "Curtain_Half", *at(1250), out))
    elif out % 360 == WAY_CURTAIN:
        ring.append(put("C%d_1" % n, "Curtain_Half", *at(-1250), out))
        ring.append(put("SecondWay", "SecondWay", *at(0), out, tags=["WAR_SecondWay"]))
        ring.append(put("C%d_2" % n, "Curtain_Half", *at(1250), out))
    else:
        for k, (t, v) in enumerate(zip((-1000, 0, 1000), {90 + 36: "ABC", 54: "CAB", 198: "BAC", 270: "ACB"}.get(out % 360, "ABC"))):
            ring.append(put("C%d_%d" % (n, k + 1), "Curtain_" + v, *at(t), out))

# ---- closure check in the world
mesh_of = lambda a: "SM_WAR_CIT_" + a["class"].rsplit("BP_WAR_CIT_", 1)[1]


def world(a, x, y):
    c, s = math.cos(math.radians(a["yaw"])), math.sin(math.radians(a["yaw"]))
    return a["at"][0] + (x * c - y * s) * a["scale"][0], a["at"][1] + (x * s + y * c) * a["scale"][1]


def corners(a, nb):
    cx, cy, z0, z1, hx, hy, yaw = nb
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return [world(a, cx + u * hx * c - v * hy * s, cy + u * hx * s + v * hy * c) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))]


def inside(poly, p):
    sg = [(q[0] - o[0]) * (p[1] - o[1]) - (q[1] - o[1]) * (p[0] - o[0]) for o, q in zip(poly, poly[1:] + poly[:1])]
    return all(v >= 0 for v in sg) or all(v <= 0 for v in sg)


worst = 0.0
for a, b in zip(ring, ring[1:] + ring[:1]):
    pa, pb = KIT[mesh_of(a)]["path"], KIT[mesh_of(b)]["path"]
    e, s = world(a, *[v * 100 for v in pa[-1]]), world(b, *[v * 100 for v in pb[0]])
    gap = math.hypot(e[0] - s[0], e[1] - s[1])
    worst = max(worst, gap)
    if gap > 2.0:
        sys.exit("joint %s -> %s is open by %.1f cm" % (a["label"], b["label"], gap))
boxes = [corners(a, nb) for a in ring for nb in KIT[mesh_of(a)]["nav_boxes"]]
way = {"MainGate": [-65, 0, 0, 0, 510, 750, 0], "SecondWay": [-115, 0, 0, 0, 430, 620, 0]}
shut = boxes + [corners(a, way[a["label"][8:]]) for a in ring if a["label"][8:] in way]
holes = {"shut": [], "open": []}
total = 0.0
for p, q in zip(line, line[1:] + line[:1]):
    L = math.hypot(q[0] - p[0], q[1] - p[1])
    for k in range(int(L / 10)):
        x, y = p[0] + (q[0] - p[0]) * k * 10 / L, p[1] + (q[1] - p[1]) * k * 10 / L
        total += 10
        for key, bx in (("shut", shut), ("open", boxes)):
            if not any(inside(b, (x, y)) for b in bx):
                holes[key].append((round(x), round(y)))
if holes["shut"]:
    sys.exit("ring open at %s" % holes["shut"][:5])
print("ring: %d pieces, %.0f m, worst joint %.2f cm, shut: closed, both ways open: %.1f m without a box" % (len(ring), total / 100, worst, len(holes["open"]) / 10))

# ---- inner wall and gateway: starts and ends inside the earth bank
P0, P1, P2 = (19470, -22306), (20300, -17600), (21700, -12300)
def along(p, q, d):
    L = math.hypot(q[0] - p[0], q[1] - p[1])
    return p[0] + (q[0] - p[0]) * d / L, p[1] + (q[1] - p[1]) * d / L
L1 = math.hypot(P1[0] - P0[0], P1[1] - P0[1])
y1 = math.degrees(math.atan2(P1[1] - P0[1], P1[0] - P0[0])) - 90
y2 = math.degrees(math.atan2(P2[1] - P1[1], P2[0] - P1[0])) - 90
gate_d = L1 - 2 * 1130 - 750
put("InnerGate", "InnerGate", *along(P0, P1, gate_d), y1)
put("Inner_1", "InnerWall_A", *along(P0, P1, gate_d - 750 - 565), y1)
for k in range(2):
    put("Inner_%d" % (k + 2), "InnerWall_" + "BA"[k], *along(P0, P1, L1 - 1130 * (1.5 - k)), y1)
for k in range(5):
    put("Inner_%d" % (k + 4), "InnerWall_" + "ABAAB"[k], *along(P1, P2, 1130 * (k + .5)), y2)

put("Barracks", "Barracks", 22600, -15400, 10)
for k, (r, t, yaw) in enumerate(((6480, 0, 18), (5680, -470, 8), (5680, 470, 28))):
    x, y = polar(18, r, t)
    put("Battery_%d" % (k + 1), "BatteryPit", x, y, yaw, 0, ["WAR_CIT_GunSpot"])     # the gun stands on the actor's origin, 6 cm up
for i, b in enumerate(AXES):
    if b not in (162, 234):                              # those tips are shot to pieces
        x, y = polar(b, 7430)
        put("Post_%d" % (i + 1), "WatchPost", x, y, b, 890)
for k, t in enumerate((-1270, 1270)):
    x, y = polar(GATE_CURTAIN, 5700 * math.cos(math.radians(21)) - 230, t)
    put("GatePost_%d" % (k + 1), "WatchPost", x, y, GATE_CURTAIN, 890)

# ---- guard at the gate: the lane of 14 m stays free, wire and hedgehogs flank it
ap = 5700 * math.cos(math.radians(21))
for k, (cls, r, t, dy) in enumerate((("LargeHedgehog", 1500, -1050, 20), ("Hedgehog4", 1900, -1500, 70), ("LargeHedgehog", 1500, 1050, 130), ("Hedgehog4", 1850, 1550, 10),
                                     ("BarbedWireLong", 1150, -1650, 90), ("BarbedWireLong", 1150, 1650, 90), ("BarbedWire", 2300, -1150, 60), ("BarbedWire", 2300, 1150, 120))):
    x, y = polar(GATE_CURTAIN, ap + r, t)
    put("Guard_%d" % (k + 1), BARR + cls, x, y, GATE_CURTAIN + dy, ground=True)
for k, (r, t, yw) in enumerate(((-900, -1380, 180), (-900, 1380, 180), (900, -1050, 0), (900, 1050, 0))):
    x, y = polar(GATE_CURTAIN, ap + r, t)
    put("GuardBags_%d" % (k + 1), "GuardBags", x, y, GATE_CURTAIN + yw, ground=True)
out = ROOT + "Saved/Warsaw/citadel/placement.json"
json.dump(dict(package="Citadel", prefix="WAR_CIT_", actors=actors), open(out, "w"), indent=1)
labels = [a["label"] for a in actors]
assert len(labels) == len(set(labels))
print(len(actors), "actors ->", out)
