"""Measures the old running gears: wheel sizes per axle bone and the old belt (width, thickness, path, texture area) per side.
Writes Saved/TrackFleet/facts/<mesh>.json."""
import glob
import json
import math
import os

ROOT = "D:/UE5Projects/RTS_Survival/Saved/TrackFleet/"
os.makedirs(ROOT + "facts", exist_ok=True)
inventory = {k.split("/")[-1]: (k, v) for k, v in json.load(open(ROOT + "inventory.json"))["meshes"].items()}


def span(values):
    return [round(min(values), 1), round(max(values), 1)]


for file in sorted(glob.glob(ROOT + "old/*.json")):
    name = os.path.basename(file)[:-5]
    d, (path, info) = json.load(open(file)), inventory[name]
    slots = [s[0] for s in info["slots"]]
    wheel_like = {b for b in info["bones"] if b.lower().startswith(("w_", "wl_", "wr_", "t26_track_tire"))}
    wheels, belts = {}, {}
    for tri, slot, uv in zip(d["tris"], d["slots"], d["uv"]):
        bones = [d["bone_names"][d["bone"][v]] for v in tri]
        points = [d["points"][v] for v in tri]
        if all(b in wheel_like for b in bones):
            wheels.setdefault(bones[0], []).append((slot, points))
        else:
            side = "left" if sum(p[1] for p in points) < 0 else "right"
            belts.setdefault((slot, side), []).append((points, uv, bones[0]))
    out = {"mesh": path, "slots": slots, "axles": {}, "belts": []}
    for bone, rows in wheels.items():
        at = info["bones"][bone]["at"]
        pts = [p for _, t in rows for p in t]
        out["axles"][bone] = {"at": at, "radius": round(max(math.hypot(p[0] - at[0], p[2] - at[2]) for p in pts), 1),
                              "x": span([p[0] for p in pts]), "y": span([p[1] for p in pts]), "z": span([p[2] for p in pts]),
                              "triangles": len(rows), "slots": sorted({s for s, _ in rows})}
    for (slot, side), rows in sorted(belts.items()):
        pts = [p for t, _, _ in rows for p in t]
        uvs = [q for _, u, _ in rows for q in u]
        out["belts"].append({"slot": slot, "side": side, "triangles": len(rows), "bones": sorted({b for _, _, b in rows}),
                             "x": span([p[0] for p in pts]), "y": span([p[1] for p in pts]), "z": span([p[2] for p in pts]),
                             "u": [round(min(q[0] for q in uvs), 3), round(max(q[0] for q in uvs), 3)] if uvs else None,
                             "v": [round(min(q[1] for q in uvs), 3), round(max(q[1] for q in uvs), 3)] if uvs else None})
    unused = [b for b in wheel_like if b not in wheels]
    out["axles_without_geometry"] = {b: info["bones"][b]["at"] for b in unused}
    json.dump(out, open(ROOT + "facts/" + name + ".json", "w"), indent=1)
    print("\n" + name, slots, "no geometry:", unused)
    left = {b: a for b, a in out["axles"].items() if a["at"][1] < 1}
    print("  L", " ".join("%s(x%.0f z%.0f r%.0f y%.0f:%.0f)" % (b, a["at"][0], a["at"][2], a["radius"], *a["y"]) for b, a in sorted(left.items(), key=lambda r: -r[1]["at"][0])))
    for b in out["belts"]:
        print("  belt slot", b["slot"], b["side"], b["triangles"], "x", b["x"], "y", b["y"], "z", b["z"], "u", b["u"], "v", b["v"], b["bones"])
