"""Ruin footprint decals for Ger_Berlin (M_RTS_FootprintDecal set; recipe of bku_r7_rows.foot_decals).
- E7 half houses, B5 corner Ls: plot slab (kerbed foundation slab 3.3 m past the walls) + a soot strip on the front;
- E5 shells, E4 stub rings: floor-plan trace under the open shell + a slab round it;
- B8 debris beds (the floor of a facade plot): plot slab.
Image right = bearing yaw, image down = yaw + 90; su along right, sv along down."""
import math
import random

import numpy as np
from shapely.geometry import Point, Polygon
from shapely.ops import unary_union

import bg_world as B

FOOT_MI = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin/Footprint/MI_BER_Foot_"
FOOT_KEYS = {"slab": "A0_FoundationSlab", "trace": "B1_FloorPlanTrace", "soot": "B0_WallBaseSoot", "apron": "B3_GritApron"}
# Ger_Berlin's ground decals sit at sort 0 (dirt, craters, cracks, puddles) and 3 (rubble atlas): the plot floor goes
# under all of them, the soot strip between the two
FOOT_SORT = {"slab": -2, "trace": -1, "soot": 1, "apron": 1}
SLAB_MARGIN = 330.0
TRACE_MARGIN = 25.0
SHARE = 0.42                 # of the eligible ruins (garden hosts always)
KEEP = ("Rus_", "Enemy", "BP_Solo_", "Ger_", "Resource_", "EmbTurret", "RTS_BP_EmbTurret")


def rect_decals(rng, out, ruin, key, c, yaw_deg, depth, front, soot=False):
    def add(k, cc, right, su, sv, mirror=None):
        if mirror is None:
            mirror = rng.random() < 0.5
        out.append({"ruin": ruin, "key": k, "mat": FOOT_MI + FOOT_KEYS[k], "x": round(float(cc[0]), 1),
                    "y": round(float(cc[1]), 1), "yaw": round(math.degrees(math.atan2(right[1], right[0])) % 360.0, 2),
                    "su": round(su), "sv": round(sv), "sort": FOOT_SORT[k], "mirror": bool(mirror),
                    "g": round(rng.uniform(0.5, 1.0), 2), "a": 1.0})

    c = np.asarray(c, float)
    t = math.radians(yaw_deg)
    X = np.array([math.cos(t), math.sin(t)])
    Y = np.array([-X[1], X[0]])
    inset, margin, max_aspect = (0.075, SLAB_MARGIN, 1.5) if key == "slab" else (0.11, TRACE_MARGIN, 2.2)
    dep = (depth + 2 * margin) / (1 - 2 * inset)
    fro = (front + 2 * margin) / (1 - 2 * inset)
    long_axis, lng, shrt = (Y, fro, dep) if fro >= dep else (X, dep, fro)
    n = max(1, int(math.ceil(lng / shrt / max_aspect)))
    for k in range(n):
        cc = c + long_axis * (lng * ((k + 0.5) / n - 0.5))
        q = rng.randrange(4)
        right = [long_axis, np.array([-long_axis[1], long_axis[0]])][q % 2] * (1 if q < 2 else -1)
        along = lng / n if q % 2 == 0 else shrt
        across = shrt if q % 2 == 0 else lng / n
        add(key, cc, right, along, across)
    if soot:
        down = X
        right = np.array([down[1], -down[0]])
        sv = 1000.0
        cs = c + X * (depth / 2.0 + 150.0 + (0.5 - 0.30) * sv)
        add("soot", cs, right, front + 200.0, sv)


def plan(P, gardens):
    W = P.W
    rng = random.Random(1945)
    hosts = {g["host"] for g in gardens}
    victims = {v for g in gardens for v in g["victims"]}
    yards = [Polygon(g["ring"]).buffer(80.0) for g in gardens]
    keep = []
    for a in W.acts:
        if "x" not in a or a["cls"] == "DecalActor":
            continue
        fol = a.get("folder", "")
        if a["cls"].startswith(KEEP) or fol.startswith("Mission") or "POI" in fol or fol.startswith(
                ("Berlin/StartResources", "Berlin/ExtraRadixite", "Berlin/GroundZero", "Berlin/ForgeStation",
                 "Berlin/RailYard", "Berlin/PowerStation", "Berlin/FieldHospital", "Berlin/Tiergarten")):
            keep.append(Point(a["x"], a["y"]).buffer(1500.0))
    keep = unary_union(keep)
    e_polys = {r["label"]: P.ruin_poly[r["label"]] for r in W.ruins if r["piece"][0] == "E" or r["piece"].startswith("B5")}
    elig = []
    for r in W.ruins:
        if not r["label"].startswith("RUIN_") or r["label"] in victims or r["s"] != [1.0, 1.0, 1.0]:
            continue
        if abs(r["cx"]) > 25500.0 or abs(r["cy"]) > 49500.0:
            continue
        p = r["piece"]
        if p.startswith(("E7_HalfHouse", "B5_CornerL")):
            kind = "slab"
        elif p.startswith(("E5_Shell1St", "E4_StubRing")):
            kind = "trace"
        elif p.startswith("B8_DebrisBed"):
            kind = "plot"
        else:
            continue
        elig.append((r, kind))
    rng.shuffle(elig)
    elig.sort(key=lambda e: e[0]["label"] not in hosts)          # garden hosts first
    out, taken, n = [], [], dict(slab=0, trace=0, plot=0, skipped=0)
    for r, kind in elig:
        is_host = r["label"] in hosts
        if not is_host and rng.random() > SHARE:
            continue
        m = SLAB_MARGIN
        foot = Polygon(B.rect_pts(r["cx"], r["cy"], r["hx"] + m, r["hy"] + m, r["yaw"]))
        if foot.intersects(P.lane_core) or (foot.intersects(keep) and not is_host):
            n["skipped"] += 1
            continue
        if any(foot.intersects(q) for lab, q in e_polys.items() if lab != r["label"] and lab not in victims):
            n["skipped"] += 1
            continue
        if any(foot.intersects(t) for t in taken) or (not is_host and any(foot.intersects(y) for y in yards)):
            n["skipped"] += 1
            continue
        taken.append(foot)
        c = (r["cx"], r["cy"])
        # pilot look: the kit's own rubble floor takes no decals, so a floor-plan trace inside a shell never shows;
        # every piece gets the kerbed slab, standing houses and shells a soot strip before the front
        rect_decals(rng, out, r["label"], "slab", c, r["yaw"], 2 * r["hx"], 2 * r["hy"], soot=(kind != "plot"))
        n[kind] += 1
    print("footprints:", n, "decals", len(out))
    return out
