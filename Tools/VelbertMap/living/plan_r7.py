"""Round 7: python plan_r7.py -> V:/RR_Velbert/living/r7/plan.json, made from the plan of round 6 (r7/before/files or living/plan.json); test/plan_r7.jpg.

Radar foil: at most 70 pieces instead of 248, in pairs along the four flight lines, none in water, ravines or the bomb graveyard, at most two in any usual view.
Train of ring 2: parks 15 m clear of stair s2. Village: two smoking chimneys, one lamp behind a shutter. All other things stay where they are."""
import importlib.util
import json
import math
import os
import random
import sys

import numpy as np
from PIL import Image

import quiet_r7

_spec = importlib.util.spec_from_file_location("living_plan", os.path.join(os.path.dirname(os.path.abspath(__file__)), "plan.py"))      # not as "plan": the workshop has a plan.py of its own
P = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(P)

NEW, OUT = P.DROP + "terrain/gen_r7/", P.DROP + "living/r7/"
ROUND_7 = {"heath/placement.json": "heath/placement_r7.json", "village/placement.json": "village/draft_placement.json", "terrain/gen/dress.json": "terrain/gen_r7/dress.json"}      # where the others stand in round 7
READ = P.read
P.read = lambda path, default: READ(ROUND_7.get(path, path), READ(path, default))
P.LAYOUT = json.load(open(NEW + "Ger_Velbert_layout.json"))
P.LAYOUT["files"]["height"] = NEW + "Ger_Velbert_height.raw"
P.HEIGHTS = P._heights()
TRAIN_2 = 19790                                      # 15 m of rail between the last wagon and the axis of the stair (s about 16590)
GRAVEYARD, MOST, STEP = (-26000.0, 33000.0, 9000.0), 70, 5200.0
FOILS = ("FoilSnag", "FoilFlat", "FoilWire")
TONE = np.asarray(Image.open(NEW + "T_VEL_GroundTone.png"))[..., 0] / 255 * 2
HIGH = np.load(NEW + "height.npy")
METRE = 100900 / 2048 / 100


def wet(x, y, metres=6.0):
    a, b, r = (50450 - x) / 100 / METRE, (y + 50450) / 100 / METRE, metres / METRE
    i, j = np.mgrid[int(a - r):int(a + r) + 2, int(b - r):int(b + r) + 2]
    near = np.hypot(i - a, j - b) <= r
    return bool((TONE[np.clip(i, 0, 2047), np.clip(j, 0, 2047)][near] < 0.23).any())


def deep(x, y, metres=7):
    """In a ravine or on its edge."""
    i, j = int((50400 - x) // 100), int((y + 50400) // 100)
    return bool((HIGH[max(i - metres, 0):i + metres + 1, max(j - metres, 0):j + metres + 1] < -150).any())


HOUSES = ("Slate", "Frame", "Farm", "Inn", "Kotten", "Barn", "CartShed", "Trafo", "Remnant")
STANDS = P.Grid()                                    # the real boxes of the pieces of the camps and the village: new things keep 2 m from a house


def fill_stands():
    size = {k: v["bounds"] for k, v in P.read("village/camp/pieces_before.json", {}).items() if isinstance(v, dict) and "bounds" in v}
    for path in ("camps/draft_placement.json", "village/placement.json"):
        for a in P.read(path, {"actors": []})["actors"]:
            name = a["class"].split(".")[-1].replace("BP_VEL_", "").removesuffix("_C")
            if name.startswith(("Ground_", "CampGround_", "Flags", "Wires", "Debris", "Mast_Guys")):
                continue                                                                              # flat or in the air
            lo_x, lo_y, _, hi_x, hi_y, _ = size.get(name, (-300, -300, 0, 300, 300, 0))
            s = a["scale"] if not isinstance(a.get("scale", 1), list) else a["scale"][0]
            more = 200 if name.startswith(HOUSES) else 0
            x, y = P.step(a["at"], a["yaw"], s * (lo_x + hi_x) / 2, s * (lo_y + hi_y) / 2)
            P.box(STANDS, x, y, s * (hi_x - lo_x) / 2 + more, s * (hi_y - lo_y) / 2 + more, a["yaw"], a["label"])


def main():
    before = P.DROP + "living/r7/before/files/plan.json"
    old = json.load(open(before if os.path.exists(before) else P.DROP + "living/plan.json"))
    P.INFO.update(json.load(open(OUT + "fbx/info.json")))
    P.fill_grids()
    fill_stands()
    plan, rng, other, moved = P.Plan(), random.Random(77), random.Random(78), []
    was = sum(i["kind"] in FOILS for i in old["items"])
    for i in old["items"]:                                                                            # everything else as it was, also in the arithmetic
        if i["kind"] in FOILS:
            continue
        i = dict(i, start=TRAIN_2) if i["label"] == "VEL_LIV_Train_02" else i
        name, (x, y, z) = i["kind"], i["at"]
        if name in P.FILL or name in ("Owl", "DeadLamp", "WoodShed", "TelegraphPole", "TarpPile"):                      # loose things: do the others stand there in round 7?
            r = plan.radius(name)
            what = P.SOLID.hit(x, y, r) or P.ROAD.hit(x, y, r * .5) or ("the first view" if math.hypot(x + 18950, y + 32250) < 900 else None) or ("water" if name != "TelegraphPole" and wet(x, y, 1.0) else None)
            if what:
                spot = None
                for n in range(400):
                    a, d = other.uniform(0, 6.28), 300 + 5 * n
                    q = (round(x + d * math.cos(a), 1), round(y + d * math.sin(a), 1))
                    if plan.why_not(name, *q) is None and not wet(*q) and not (-21500 < q[0] < -17700 and abs(q[1] + 31200) < 4400):
                        spot = q
                        break
                moved.append((i["label"], what, [x, y], spot))
                if spot is None:
                    continue
                i = dict(i, at=[spot[0], spot[1], z])
        plan.items.append(i)
        number = i["label"].rsplit("_", 1)[1]
        plan.count[name] = max(plan.count.get(name, 0), int(number) if number.isdigit() else 0)            # new ones get a number of their own
        x, y, z = i["at"]
        if i["kind"] not in P.DUST and i["kind"] != "Train":
            plan.own.add(x, y, plan.radius(i["kind"]), i["label"])
        spots = [(x, y)] if i["kind"] != "Train" else [(x + p[0], y + p[1]) for p in i["ring"][::6]]
        for v in plan.views:
            for a, b in spots:
                for k in v.shows(i["kind"], (a, b, (P.ground(a, b) if z is None else z) + 100)):
                    if i["label"] not in v.seen[k]:
                        v.seen[k].append(i["label"])
    foil_in = {k: 0 for k in plan.views[0].seen}
    why = {}

    def bad(name, x, y):
        w = plan.why_not(name, x, y, margin=70)
        if w or wet(x, y):
            return w or "water"
        if STANDS.hit(x, y, plan.radius(name)):
            return "house or camp"
        if deep(x, y):
            return "ravine"
        if math.hypot(x - GRAVEYARD[0], y - GRAVEYARD[1]) < GRAVEYARD[2]:
            return "graveyard"
        if any(foil_in[k] >= 2 for k in plan.views[0].shows(name, (x, y, P.ground(x, y) + 100))):
            return "two in the view already"
        return None

    def drop(name, x, y, reach, yaw):
        w = None
        for n in range(60):
            a, d = rng.uniform(0, 6.28), reach * (n + 1) / 60
            px, py = x + d * math.cos(a), y + d * math.sin(a)
            w = bad(name, px, py)
            if w is None:
                item = plan.put(name, px, py, None, yaw)
                for k in plan.views[0].shows(name, (px, py, P.ground(px, py) + 100)):
                    foil_in[k] += 1
                return item
        why[w] = why.get(w, 0) + 1
        return None

    pairs, n = 0, 0
    lines = [p["points"] for p in P.LAYOUT["paths"] if p["id"].startswith("flight")]
    for line in lines:
        way = rng.uniform(800, 2600)
        for (x0, y0), (x1, y1) in zip(line[:-1], line[1:]):
            run, h = math.hypot(x1 - x0, y1 - y0), math.atan2(y1 - y0, x1 - x0)
            while way < run:
                off, t = rng.gauss(0, 420), way / run                                                 # the wind spread it to both sides
                x, y = x0 + (x1 - x0) * t - math.sin(h) * off, y0 + (y1 - y0) * t + math.cos(h) * off
                n += 1
                hang = FOILS[0] if n % 2 else FOILS[2]
                first = drop(hang, x, y, 1100, rng.uniform(-24, 24)) if plan.count.get("FoilSnag", 0) + plan.count.get("FoilWire", 0) + plan.count.get("FoilFlat", 0) < MOST - 2 else None
                if first:                                                                             # and the bundle it came from, 5 to 9 m back on the line
                    d = rng.uniform(500, 900)
                    if drop("FoilFlat", first["at"][0] - d * math.cos(h), first["at"][1] - d * math.sin(h), 420, math.degrees(h) + rng.uniform(-16, 16)):
                        pairs += 1
                way += STEP * rng.uniform(.82, 1.2)
            way -= run
    for house, at in (("VEL_VIL_Slate_A_01", (-60, 263, 1131)), ("VEL_VIL_Inn_A_01", (80, 443, 1160))):
        spot = next(a for a in P.read("village/placement.json", {})["actors"] if a["label"] == house)["at"]
        q = plan.put("ChimneyCowl", spot[0], spot[1], None, 0, on_house=house, house_at=at)
        q["at"][2] = None
    house = next(a for a in P.read("village/placement.json", {})["actors"] if a["label"] == "VEL_VIL_Frame_A_01")
    plan.put("WindowLamp", house["at"][0] - 470, house["at"][1], None, house["yaw"] - 180, on_house=house["label"], house_at=(470, 0, 162.5))
    middle = P.report(plan)
    first_view = lambda x, y: -21500 < x < -17700 and abs(y + 31200) < 4400                             # noqa: E731
    quiet = quiet_r7.add(P, plan, random.Random(79), wet, deep, first_view, STANDS) if "--no-quiet" not in sys.argv else {}
    after = P.report(plan)
    print("without the quiet ones", {k: v for k, v in middle["30 m"].items() if k != "thin"})
    print("quiet: %d (%s)" % (sum(map(len, quiet.values())), {k: len(v) for k, v in quiet.items()}))
    foil = [i for i in plan.items if i["kind"] in FOILS]
    names = [i["label"] for i in plan.items]
    if len(set(names)) != len(names):
        raise SystemExit("two things with one name: %s" % sorted(n for n in set(names) if names.count(n) > 1)[:9])
    json.dump(dict(items=plan.items, left_out=old["left_out"], coverage=after), open(OUT + "plan.json", "w"), indent=1)
    P.DROP, keep = OUT, P.DROP
    P.COLOURS.update(FoilSnag=(150, 200, 255), FoilFlat=(90, 140, 255), FoilWire=(200, 230, 255), TarpCorner=(200, 120, 60), PostRag=(255, 120, 160), Reeds=(90, 230, 120), DeadLamp=(120, 90, 255), ChimneyCowl=(255, 0, 255), WindowLamp=(255, 0, 255))
    os.makedirs(OUT + "living/test", exist_ok=True)
    P.picture(plan)
    P.DROP = keep
    print("foil: %d before, %d now (%s), %d full pairs; no place: %s" % (was, len(foil), {k: plan.count.get(k, 0) for k in FOILS}, pairs, why))
    print("wet %d, ravine %d, graveyard %d, most in one usual view %d" % (sum(wet(*i["at"][:2], 5) for i in foil), sum(deep(*i["at"][:2], 0) for i in foil), sum(math.hypot(i["at"][0] - GRAVEYARD[0], i["at"][1] - GRAVEYARD[1]) < GRAVEYARD[2] for i in foil), max(foil_in.values())))
    for arm in ("30 m", "52 m"):
        print(arm, {k: v for k, v in after[arm].items() if k != "thin"}, "before", {k: v for k, v in old["coverage"][arm].items() if k != "thin"})
    print({k: v for k, v in after.items() if not k.endswith(" m")})
    print("moved for the others: %d" % len(moved), *moved, sep="\n   ")
    print(len(plan.items), "things, before", len(old["items"]))


if __name__ == "__main__":
    main()
