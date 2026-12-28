"""Writes a first gears/<Gear>/gear.json for every running gear from the measurements. Never overwrites one that exists."""
import json
import os
import gear_path

GEARS = {  # name: (meshes, name of the real track, width of a real link in cm, real links per side)
    "KV1": ["SK_KV_1_Tracks"], "T34": ["SK_T34_Tracks"], "Pz38t": ["SK_Tracks_PZ38_T"], "Panzer1": ["SK_Pazner1_Tracks"],
    "PanzerIV": ["SK_PanzerIV_Tracks"], "PanzerIII": ["SK_PanzerIII_Tracks"], "TigerI": ["SK_DessertTiger_Tracks"],
    "TigerII": ["SK_Tracks_TigerII"], "PantherG": ["PantherG_Tracks"], "PantherD": ["SK_Panther_Tracks"], "BT7": ["SK_BT-7_Tracks"],
    "E25": ["SK_E25_Tracks"], "E100": ["SK_E100_Tracks"], "Marder1": ["SK_Marder_Tracks"], "T35": ["SK_T35_Tracks"],
    "MS1": ["SK_MS1_Tracks"], "SMK": ["SK_SMK_Tracks"], "Sdkfz251": ["SK_SDKFZ251_Tracks"], "Sdkfz250": ["SK_Sdkfz_250_Tracks"],
    "Sdkfz9": ["SK_Sd_Kfz_9"], "Sdkfz7": ["SK_SKDFZ-7-Tracks"], "Panzerwerfer": ["SK_PanzerWerfer_Tracks"],
    "RocketTruck": ["SK_RocketTruck_Tracks"], "Kettenkrad": ["SK_Kettenkrad_Chasis"],
    "T26": ["Tank_t26_TrackedSim", "SK_T26_Soviet_AnimatedParts", "SK_T26_Harvest_OxParts", "SK_T26_Harvest_WeevilParts"]}


def draft(names):
    known = [json.load(open(gear_path.DATA + "facts/%s.json" % n)) for n in names]
    f = known[0]
    belts = {}
    for b in f["belts"]:
        if b["triangles"] > 50 and b["y"][1] * b["y"][0] > 0 and len(b["bones"]) == 1 or b["triangles"] in range(100, 700):
            if not any("tower" in x or "turret" in x for x in b["bones"]):
                belts[b["side"]] = b
    front, back = belts["left"]["x"][1], belts["left"]["x"][0]
    left = {n: a for n, a in f["axles"].items() if a["at"][1] < 1}
    right = {n: a for n, a in f["axles"].items() if a["at"][1] > -1}
    pairs = []
    for n, a in left.items():
        mate = min(right, key=lambda r: abs(right[r]["at"][0] - a["at"][0]) + abs(right[r]["at"][2] - a["at"][2]))
        pairs.append({"left": n, "right": mate, "x": a["at"][0], "z": a["at"][2], "radius": min(a["radius"], right[mate]["radius"])})
    steered = [p for p in pairs if p["x"] > front]
    inside = sorted((p for p in pairs if p["x"] <= front), key=lambda p: -p["x"])
    ends = [inside[0], inside[-1]]
    ground = min(p["z"] - p["radius"] for p in inside)
    middle = (belts["left"]["z"][0] + belts["left"]["z"][1]) / 2
    rollers = [p for p in inside if p not in ends and p["z"] - p["radius"] > middle - 12]
    lower = [p for p in inside if p not in rollers]
    axles = [dict(p, role="End" if p in ends or p["z"] - p["radius"] > ground + 12 else "Road") for p in lower]
    axles += [dict(p, role="Steered") for p in steered] + [dict(p, role="ReturnRoller") for p in rollers]
    half = [(b["y"][1] - b["y"][0]) / 2 for b in belts.values()]
    spec = {"meshes": [k["mesh"] for k in known], "vehicle_track": "",
            "axles": [{"left": p["left"], "right": p["right"], "role": p["role"], "radius": round(p["radius"], 1)} for p in axles],
            "links_per_side": 0, "track_thickness": 4.0, "max_compression": 0, "max_droop": 0, "upper_run_sag": 4.0,
            "track_y": {s: round(sum(b["y"]) / 2, 1) for s, b in belts.items()}, "half_width": round(min(half), 1),
            "far_uv": {"outer": [0.753, 0.997, 0.05, 0.15], "inner": [0.503, 0.747, 0.05, 0.15], "along": "v"}}
    size = max(p["radius"] for p in lower)
    spec["max_compression"], spec["max_droop"] = round(min(16.0, 0.42 * size), 1), round(min(9.8, 0.25 * size), 1)
    points = gear_path.loop(gear_path.circles(spec), 4.0)
    length = sum(((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** 0.5 for a, b in zip(points, points[1:]))
    spec["links_per_side"] = max(40, min(100, round(length / 14)))
    spec["_measured"] = {"loop_length": round(length, 1), "old_belt": belts, "lowest_wheel": round(ground, 1)}
    return spec


for gear, names in GEARS.items():
    path = gear_path.HERE + "gears/%s/gear.json" % gear
    if os.path.exists(path):
        continue
    os.makedirs(os.path.dirname(path), exist_ok=True)
    spec = draft(names)
    json.dump(spec, open(path, "w"), indent=1)
    print(gear, "loop", spec["_measured"]["loop_length"], "links", spec["links_per_side"], "y", spec["track_y"], "hw", spec["half_width"], "|", " ".join("%s:%s%.0f" % (a["left"], a["role"][0], a["radius"]) for a in spec["axles"]))
