"""Every actor of the package guns on Ger_Velbert, placed by hand (cm, x north, y east), checked against ground, roads and the other packages.

    python guns_placement.py      -> V:/RR_Velbert/guns/placement.json, moving.json and a list of doubts
"""
import glob
import json
import math
import os

import numpy as np

import guns_layout as GL
import vg_places as PL

HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns/"
OUT = "V:/RR_Velbert/guns/"
G = json.load(open("V:/RR_Velbert/terrain/gen/ground_profile.json"))["height_grid"]
H = np.load(G["file"])
LAY = json.load(open("D:/UE5Projects/RTS_Survival/MapDesigner/MissionIdeas/decoy/decoy_C.layout.json", encoding="utf8"))
KIT = json.load(open(OUT + "kit.json"))
ACT, DOUBT, LOW = [], [], []


def z(x, y):
    r, c = (G["first"][0] - x) / G["step_cm"], (y - G["first"][1]) / G["step_cm"]
    i, j = int(r), int(c)
    f, g = r - i, c - j
    return float(H[i, j] * (1 - f) * (1 - g) + H[i + 1, j] * f * (1 - g) + H[i, j + 1] * (1 - f) * g + H[i + 1, j + 1] * f * g)


ROADS = [p.get("points") or p.get("line") for p in LAY["paths"] if p["id"] in ("high_road", "north_road", "ammo")]
SPANS = [f["ends"] for f in LAY["features"] if f.get("span")]
LOW_OK = ()                                                                                 # labels that may stand below -100 cm (ravine beds): none
CRATERS = [(f["blob"]["at"], f["blob"]["r"]) for f in LAY["regions"] if f.get("look") == "crater"]
FREE = [((22400, -12400), 2500), ((22400, 8200), 2500), ((24600, 30800), 2500), ((-24300, 35200), 600)]                    # Purple Death sites (final) and the canister in the graveyard
OTHERS = [(a["label"], a["at"]) for p in glob.glob("V:/RR_Velbert/*/placement.json") if "/guns" not in p.replace("\\", "/") for a in json.load(open(p, encoding="utf-8-sig"))["actors"]]

INSIDE = [("%s of place %d, %s" % (i[1], n, k), (100 * (p["at"][0] + i[2][0]), 100 * (p["at"][1] + i[2][1]))) for n, p in GL.PLACES.items() for k, s in PL.PLACES[n]().items() for i in s.items]
PADS = [(100 * (p["at"][0] + q[0]), 100 * (p["at"][1] + q[1])) for p in GL.PLACES.values() for q in p["pads"]]


def road_distance(x, y, lines=None):
    best = 1e9
    for pts in lines or ROADS:
        for a, b in zip(pts, pts[1:]):
            d = (b[0] - a[0], b[1] - a[1])
            t = max(0, min(1, ((x - a[0]) * d[0] + (y - a[1]) * d[1]) / max(d[0] ** 2 + d[1] ** 2, 1)))
            best = min(best, math.dist((x, y), (a[0] + d[0] * t, a[1] + d[1] * t)))
    return best


def put(cls, label, x, y, yaw=0.0, size=150, road=500, tags=(), ground=True, pitch=0.0, flat=25, dz=0.0, full=False):
    e = dict(label="VEL_GUN_" + label, **{"class": "%s%s.%s_C" % (HOME, cls, cls)}, at=[round(x, 1), round(y, 1), round(z(x, y), 1)], yaw=round(yaw, 1), scale=1, ground=ground, tags=list(tags), props={})
    if pitch:
        e["pitch"] = round(pitch, 2)
    if dz:
        e["dz"] = dz
    ACT.append(e)
    if ground and e["at"][2] < -100 and e["label"] not in LOW_OK:
        LOW.append("%s: ground at %.0f cm, in a ravine" % (e["label"], e["at"][2]))
    if road_distance(x, y, SPANS) < 700 + size:
        DOUBT.append("%s: %.0f cm from the middle line of a bridge" % (label, road_distance(x, y, SPANS)))
    ring = [z(x + size * math.cos(a), y + size * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 12, endpoint=False)]
    if max(ring) - min(ring) > flat:
        DOUBT.append("%s: ground differs %.0f cm over %d cm" % (label, max(ring) - min(ring), 2 * size))
    if road_distance(x, y) < road:
        DOUBT.append("%s: %.0f cm from a road's middle" % (label, road_distance(x, y)))
    for c, r in CRATERS:
        if math.dist((x, y), c) < r + size * 0.6:
            DOUBT.append("%s: in the crater at %s" % (label, c))
    for c, r in FREE:
        if math.dist((x, y), c) < r + size:
            DOUBT.append("%s: in the free spot at %s" % (label, c))
    for n, at in INSIDE if not label.startswith("GunPlace") else ():
        if math.dist((x, y), at) < size + 150:
            DOUBT.append("%s: %.0f cm from my own %s" % (label, math.dist((x, y), at), n))
    for c in PADS if not label.startswith("GunPlace") else ():
        if math.dist((x, y), c) < 830 + size:
            DOUBT.append("%s: %.0f cm from the middle of a pad, on its bank" % (label, math.dist((x, y), c)))
    for n, at in OTHERS:
        if math.dist((x, y), at[:2]) < size + 200:
            DOUBT.append("%s: %.0f cm from %s" % (label, math.dist((x, y), at[:2]), n))


def line(name, pts, broken=()):
    """Field telephone: poles about 20 m apart, wires between them; at a broken pole the wires are down."""
    poles = []
    for a, b in zip(pts, pts[1:]):
        n = max(1, round(math.dist(a, b) / 2000))
        poles += [(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n) for i in range(n)]
    poles.append(tuple(pts[-1]))
    for i, p in enumerate(poles):
        q = poles[i + 1] if i + 1 < len(poles) else None
        o = poles[i - 1] if i else None
        d = (q or p)[0] - (o or p)[0], (q or p)[1] - (o or p)[1]
        yaw = math.degrees(math.atan2(d[1], d[0]))
        put("BP_VEL_GUN_WirePole%d" % (i in broken), "%s_Pole%02d" % (name, i), *p, yaw=yaw, size=40, road=350)
        if q and i not in broken and i + 1 not in broken:
            L = math.dist(p, q)
            if abs(L - 2000) > 260:
                DOUBT.append("%s span %d is %.0f cm" % (name, i, L))
            put("BP_VEL_GUN_WireSpan", "%s_Wire%02d" % (name, i), *p, yaw=math.degrees(math.atan2(q[1] - p[1], q[0] - p[0])), size=10, road=0, pitch=math.degrees(math.atan2(z(*q) - z(*p), L)))
            ACT[-1]["scale"] = [round(L / 2000, 4), 1, 1]


def main():
    put("BP_VEL_ControlBunker", "ControlBunker", -7800, -5600, 110, 650, tags=["VEL_ControlBunker"])
    put("BP_VEL_ObservationPost", "ObservationPost", -20600, 29200, 10, 500, tags=["VEL_ObservationPost"])
    for n, at in ((1, (23800, -21800)), (2, (26600, 2500)), (3, (27900, 26600))):
        put("BP_VEL_GunPlace_%d" % n, "GunPlace_%d" % n, *at, yaw=0, size=1100, road=1200, tags=["VEL_GunPlace_%d" % n])
    # cables of the bunker run on towards the works
    b = math.radians(110)
    for k in range(7):
        lx, ly = -2.2, -5.9 - 1.5 - 3 * k
        x, y = -7800 + 100 * (lx * math.cos(b) - ly * math.sin(b)), -5600 + 100 * (lx * math.sin(b) + ly * math.cos(b))
        x2, y2 = x + 300 * math.sin(b), y - 300 * math.cos(b)
        put("BP_VEL_GUN_CableDuct", "Duct_%d" % k, x, y, 110, 60, 0, flat=60)
    # what searches the night: light, ears and their current, in groups
    put("BP_VEL_GUN_Searchlight", "Searchlight_1", 22950, -17250, 205, 200, tags=["VEL_Searchlight_1"])
    put("BP_VEL_GUN_GeneratorTruck", "Generator_1", 23950, -16500, 250, 300)
    put("BP_VEL_GUN_Locator", "Locator_1", 22050, -16250, 220, 220, tags=["VEL_Locator_1"])
    put("BP_VEL_GUN_BagWall1", "Light1_Bags", 22560, -17250, -90, 100)
    put("BP_VEL_GUN_Barrels", "Light1_Barrels", 24450, -16150, 30, 100)
    put("BP_VEL_GUN_Searchlight", "Searchlight_2", 22300, 11300, 170, 200, tags=["VEL_Searchlight_2"])
    put("BP_VEL_GUN_GeneratorTruck", "Generator_2", 23500, 11950, 300, 300)
    put("BP_VEL_GUN_Barrels", "Light2_Barrels", 23750, 11150, 120, 100)
    put("BP_VEL_GUN_BagWall1", "Light2_Bags", 21920, 11300, -90, 100)
    put("BP_VEL_GUN_Searchlight", "Searchlight_3", -19300, 27900, 250, 200, tags=["VEL_Searchlight_3"])
    put("BP_VEL_GUN_GeneratorTruck", "Generator_3", -18500, 28700, 200, 300)
    put("BP_VEL_GUN_Locator", "Locator_2", -9100, -4700, 235, 220, tags=["VEL_Locator_2"])
    # ammunition road: three dumps on the south side, and one at its end
    for k, rows in enumerate(((("TarpStack0", -90, -120, 8), ("CrateStack", 60, 330, 84), ("Barrels", 130, -480, 20)),
                              (("ShellStack", -60, -260, 92), ("TarpStack1", -120, 180, -5), ("CrateOpen", 180, 420, 40), ("CaseRack", 40, 560, 95)),
                              (("CrateStack", -40, -240, 3), ("TarpStack0", -60, 210, -8), ("CrateOpen", 220, -60, 110), ("BagWall1", -330, 0, 90)))):
        cx, cy = ((25330, -35600), (25130, -31400), (24620, -27300))[k]
        for name, dx, dy, t in rows:
            put("BP_VEL_GUN_" + name, "Dump%d_%s" % (k + 1, name), cx + dx, cy + dy, t, 130, 650)
        put("BP_VEL_GUN_SignAmmo", "Dump%d_Sign" % (k + 1), cx + 330, cy - 760, 4 - 5 * k, 50, 350)
    # signs: they read from the south
    for name, x, y, t in (("SignBattery", 23700, -15500, 6), ("SignLightsOut", 22100, -8300, -5), ("SignShield", 22000, -5250, 4), ("SignWeight", 20850, 3000, -8), ("SignWeight", 24500, 26000, 6),
                          ("SignShield", 21300, 18700, -4), ("SignLightsOut", 22950, 25600, 10), ("SignPlace", -13750, -30300, 8), ("SignBattery", 25350, -37100, -6), ("SignPlace", -5000, 31000, -12)):
        i = sum(a["label"].startswith("VEL_GUN_" + name) for a in ACT)
        put("BP_VEL_GUN_" + name, "%s_%d" % (name, i + 1), x, y, t, 60, 380)
    # duds of 1943
    for name, x, y, t in (("Grave_Opened", -25500, 34000, 15), ("Grave_Dud1000", -26250, 35250, 40), ("Grave_DudCookie", -25150, 36150, -25), ("Grave_Dud500", -23100, 34000, 80), ("Grave_DudSticks", -26900, 34050, 10),
                          ("Grave_Dud500", -25700, 37000, 200), ("Grave_DudSticks", -22700, 35500, 130)):
        i = sum(a["label"].startswith("VEL_GUN_" + name) for a in ACT)
        put("BP_VEL_GUN_" + name, "%s_%d" % (name, i + 1), x, y, t, 170, flat=45)
    for i, (x, y, t) in enumerate(((-27700, 34900, 5), (-22000, 33500, -14), (-25900, 31100, 10))):
        put("BP_VEL_GUN_SignDuds", "SignDuds_%d" % (i + 1), x, y, t, 60)
    line("LinePost", [(-20000, 29900), (-12400, 29400), (-4950, 29250)], broken=(5,))
    line("Line1", [(24650, -19750), (25100, -16000)], broken=())
    line("Line2", [(27000, 450), (24900, 600), (22750, 1150)], broken=())                        # along the rim of the ravine to the bridge head
    line("Line3", [(26950, 29050), (25450, 27500)], broken=())
    if LOW:                                                                                  # nothing is written
        raise SystemExit("REFUSED, placement.json not written:\n" + "\n".join(LOW))
    json.dump(dict(package="Guns", prefix="VEL_GUN_", actors=ACT), open(OUT + "placement.json", "w"), indent=1)
    S = KIT["sockets"]
    move = dict(note="Unreal frame, cm. The parts are movable components of the placed Blueprints (names = 'component'); find the actors by tag. Yaw turns about the actor's Z, pitch about the part's own Y. "
                "Beam: from 'beam' along the head's +X. My Blueprints never turn anything themselves.",
                searchlights=[dict(tag=a["tags"][0], at=a["at"], yaw=a["yaw"], turn=dict(component="SearchlightYoke", at_cm=[v * 100 for v in S["SearchlightBase"]["Turn"]]),
                                   head=dict(component="SearchlightHead", above_yoke_cm=[v * 100 for v in S["SearchlightYoke"]["Pitch"]], beam_cm=[v * 100 for v in S["SearchlightHead"]["Beam"]]))
                              for a in ACT if a["label"].startswith("VEL_GUN_Searchlight")],
                locators=[dict(tag=a["tags"][0], at=a["at"], yaw=a["yaw"], turn=dict(component="LocatorHorns", at_cm=[v * 100 for v in S["LocatorBase"]["Turn"]])) for a in ACT if a["label"].startswith("VEL_GUN_Locator")],
                generators=[dict(label=a["label"], at=a["at"], yaw=a["yaw"], exhaust_cm=[v * 100 for v in S["GeneratorTruck"]["Exhaust"]]) for a in ACT if a["label"].startswith("VEL_GUN_Generator")])
    json.dump(move, open(OUT + "moving.json", "w"), indent=1)
    print(len(ACT), "actors")
    for d in DOUBT:
        print("DOUBT", d)


main()
