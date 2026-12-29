"""picture.py <mesh> [...] : Saved/TowFleet/pictures/<mesh>.png, the packed gun from the side and from above, with what guns/<mesh>.json says:
wheels (green carrying, orange not), tow eye (red), centre of mass (blue), ground (z = 0)."""
import json, os, sys
import numpy as np
from PIL import Image, ImageDraw
import posed
HERE = os.path.dirname(os.path.abspath(__file__)) + "/"
W, H, PAD = 1500, 620, 40
os.makedirs(posed.R + "pictures", exist_ok=True)
for name in sys.argv[1:]:
    facts, poses, packed, _ = posed.load(name)
    path = HERE + "guns/" + name + ".json"
    spec = json.load(open(path)) if os.path.exists(path) else {}
    everything = np.vstack(list(packed.values()))
    low, high = everything.min(0), everything.max(0)
    scale = min((W - 2 * PAD) / (high[0] - low[0]), (H - 2 * PAD) / max(high[2] - low[2], high[1] - low[1]))
    image = Image.new("RGB", (W, 2 * H), "white"); draw = ImageDraw.Draw(image)
    colours = {b: ((37 * i) % 170 + 40, (91 * i) % 170 + 40, (53 * i) % 170 + 40) for i, b in enumerate(packed)}
    # Drawn as triangle edges, so that thin parts show as well.
    order = {b: i for i, b in enumerate(facts["bone_names"])}
    place = np.zeros((len(facts["points"]), 3)); owner = np.array(facts["bone"])
    for bone, points in packed.items():
        place[owner == order[bone]] = points
    for view, axis in ((0, 2), (1, 1)):
        spot = lambda p: (PAD + (p[0] - low[0]) * scale, view * H + H - PAD - (p[axis] - low[axis]) * scale)
        for bone in packed:
            for t in facts["tris"]:
                if owner[t[0]] == order[bone]:
                    a, b, c = (spot(place[k]) for k in t); draw.line([a, b, c, a], fill=colours[bone])
        if view == 0:
            draw.line([(0, spot((0, 0, 0))[1]), (W, spot((0, 0, 0))[1])], fill="black", width=2)
        for axle in spec.get("axles", []):
            for side in ("left", "right"):
                x, y = spot(axle[side + "_centre"]); r = axle["radius"] * scale; c = (0, 170, 0) if axle["carries_weight"] else (240, 140, 0)
                if view == 0: draw.ellipse([x - r, y - r, x + r, y + r], outline=c, width=3)
                draw.line([x - 6, y, x + 6, y], fill=c, width=3); draw.line([x, y - 6, x, y + 6], fill=c, width=3)
        for key, c in (("tow_eye", (230, 0, 0)), ("centre_of_mass", (0, 60, 230))):
            if key in spec:
                x, y = spot(spec[key]); draw.ellipse([x - 7, y - 7, x + 7, y + 7], fill=c)
    draw.text((10, 8), name, fill="black"); image.save(posed.R + "pictures/" + name + ".png"); print(name)
