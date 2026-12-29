"""The owner's rule as numbers: no flat surfaces, no single colour, metal that is metal.

    python pbr_gate.py <texture_sets.json> [--sheet out.jpg]

texture_sets.json: [{"name": "VEL_DummyHall", "base": "..._BC.png", "normal": "..._N.png", "orm": "..._ORM.png", "has_metal": true}, ...]
ORM = occlusion, roughness, metallic. Pixels where the base colour has alpha 0, or that are pure black in base and ORM, count as empty atlas.
Exit code 0 = every set passes. A pass is the minimum, not the goal: judge the look at the game camera under the map's night light too.
"""
import json
import sys

import numpy as np
from PIL import Image

LIMITS = {"tone": 0.055, "hues": 3, "largest_colour": 0.60, "relief": 0.10, "relief_area": 0.25, "rough": 0.06, "metal_area": 0.02}


def load(path, mode, size=512):
    return np.asarray(Image.open(path).convert(mode).resize((size, size), Image.BOX), dtype=np.float32) / 255


def measure(entry):
    base, normal, orm = load(entry["base"], "RGBA"), load(entry["normal"], "RGB"), load(entry["orm"], "RGB")
    opaque = base[..., 3] > 0.02
    if opaque.mean() < 0.05:  # alpha holds something else, not the shape of the atlas
        opaque[:] = True
    used = opaque & ~((base[..., :3].max(-1) < 0.004) & (orm.max(-1) < 0.004))
    if not used.any():
        raise ValueError("%s: nothing but empty atlas" % entry["name"])
    colour, surface, slope = base[..., :3][used], orm[used], normal[used][:, :2] * 2 - 1
    light = colour @ np.array([0.3, 0.59, 0.11], dtype=np.float32)
    # colour families: tone and tint in coarse steps, so shades of one paint count as one
    tint = np.round((colour - light[:, None]) / 0.035).astype(int)
    keys = np.stack([np.round(light / 0.10).astype(int), tint[:, 0], tint[:, 2]], 1)
    _, counts = np.unique(keys, axis=0, return_counts=True)
    share = np.sort(counts)[::-1] / counts.sum()
    steep = np.hypot(slope[:, 0], slope[:, 1])
    return {"tone": float(light.std()), "hues": int((share > 0.04).sum()), "largest_colour": float(share[0]),
            "relief": float(np.sqrt((steep ** 2).mean())), "relief_area": float((steep > 0.05).mean()),
            "rough": float(surface[:, 1].std()), "metal_area": float((surface[:, 2] > 0.7).mean()),
            "metal_other": float((surface[:, 2] < 0.2).mean())}


def faults(entry, found):
    out = []
    for key in ("tone", "hues", "relief", "relief_area", "rough"):
        if found[key] < LIMITS[key]:
            out.append("%s %.3g < %.3g" % (key, found[key], LIMITS[key]))
    if found["largest_colour"] > LIMITS["largest_colour"]:
        out.append("one colour covers %.0f %%" % (100 * found["largest_colour"]))
    if entry.get("has_metal", True):
        if found["metal_area"] < LIMITS["metal_area"]:
            out.append("metal on %.1f %% of the surface" % (100 * found["metal_area"]))
        if found["metal_other"] < 0.02:
            out.append("metal everywhere, no paint, rust or dirt on it")
    return out


def main():
    with open(sys.argv[1], encoding="utf-8") as handle:
        entries = json.load(handle)
    bad = 0
    for entry in entries:
        found = measure(entry)
        wrong = faults(entry, found)
        bad += bool(wrong)
        print("%-4s %-34s %s%s" % ("BAD" if wrong else "ok", entry["name"], " ".join("%s=%.3g" % pair for pair in found.items()),
                                   "\n       " + "; ".join(wrong) if wrong else ""))
    if "--sheet" in sys.argv:
        sheet = Image.new("RGB", (3 * 260, 260 * len(entries)))
        for row, entry in enumerate(entries):
            for column, key in enumerate(("base", "normal", "orm")):
                sheet.paste(Image.open(entry[key]).convert("RGB").resize((256, 256)), (column * 260, row * 260))
        sheet.save(sys.argv[sys.argv.index("--sheet") + 1], quality=88)
    print("%d of %d sets pass" % (len(entries) - bad, len(entries)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
