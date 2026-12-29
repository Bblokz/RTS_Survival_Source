"""Draw a storyboard of the films from the layout or the measured map. CPU only, no Unreal.

    python -X utf8 -B preview.py [film ...]      # V:/RR_Velbert/cinema/preview/<film>.png: start, middle and end of every shot

Needs V:/RR_Velbert/cinema/surface.json from layout_surface.py or check_on_map.py: what lies on top every 2 m. Everything is a column up to that height, so
bridges and wires look solid, and things without collision (smoke, trees) are missing.
"""
import json
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

import camera as cam
import script_films

OUT = cam.OUT
W, H = 480, 270
# By the start of the actor's name: G_ and B_ come from layout_surface.py, VEL_ from the real map.
COLOURS = {"G_HILL": (170, 156, 104), "G_BED": (128, 126, 122), "G_BURNT": (74, 66, 60), "G_FIELD": (178, 146, 88), "G_ASH": (112, 100, 86),
           "G_ROAD": (92, 98, 106), "G_RAIL": (60, 50, 46), "G_BRIDGE": (190, 184, 170), "B_hall_10": (150, 70, 56), "B_hall_11": (150, 70, 56),
           "B_hall_12": (150, 70, 56), "B_hall": (226, 206, 158), "B_drum": (206, 150, 84), "B_chimney": (200, 176, 150), "B_bunker": (120, 150, 190),
           "B_tower": (90, 170, 160), "B_ruin": (140, 120, 130), "B_boulder": (120, 120, 116),
           "VEL_DEC": (226, 206, 158), "VEL_WOR": (150, 70, 56), "VEL_GUN": (120, 150, 190), "VEL_BRI": (190, 184, 170), "VEL_HEA": (120, 120, 100),
           "VEL_VIL": (140, 120, 130), "VEL_DEA": (150, 90, 180), "VEL_LIV": (110, 130, 120)}
GRASS, HILL, BED = (118, 116, 84), (170, 156, 104), (128, 126, 122)
# Boxes of script_films.py: half size in cells, height, colour.
STAND_INS = {"truck": (1, 260, (220, 60, 50)), "tank": (1, 260, (70, 120, 220)), "gun": (1, 220, (220, 60, 50)), "hq": (3, 700, (70, 120, 220)),
             "lamp": (0, 320, (255, 220, 90)), "canister": (1, 160, (150, 60, 190))}


def surface(stand_ins=()):
    data = json.loads((OUT / "surface.json").read_text(encoding="utf-8"))
    shape = [2 * half // data["step"] + 1 for half in data["half"]]
    top, owner = np.array(data["heights"], float).reshape(shape), np.array(data["owners"]).reshape(shape)
    names = [re.sub(r"^STAND_[a-z]+_", "B_", name) for name in data["names"]]          # the grey boxes of the early map
    kinds = [next((np.array(c) for key, c in COLOURS.items() if name.startswith(key)), None) for name in names]
    colour = np.where(top[..., None] > 600, HILL, np.where(top[..., None] > -300, GRASS, BED)).astype(float)
    for number, kind in enumerate(kinds):
        if kind is not None:
            colour[owner == number] = kind
    for kind, x, y in stand_ins:
        size, high, paint = STAND_INS[kind]
        i, j = round((x + data["half"][0]) / data["step"]), round((y + data["half"][1]) / data["step"])
        cells = np.s_[max(i - size, 0):i + size + 1, max(j - size, 0):j + size + 1]
        top[cells], colour[cells] = cam.height(x, y) + high, paint
    slope = np.gradient(top)[1]
    return top, colour * np.clip(1 + slope / 3000, 0.7, 1.2)[..., None], data["step"], data["half"]


def draw(state, scene):
    top, colour, step, half = scene
    eye, (f, r, u) = np.array(cam.camera(state)), map(np.array, cam.axes(state[1], state[2]))
    sx, sy = np.meshgrid((np.arange(W) + .5) / W * 2 - 1, 1 - (np.arange(H) + .5) / H * 2)
    ray = f + sx[..., None] * r + sy[..., None] * u / cam.ASPECT
    rays = ray.reshape(-1, 3)
    image = np.full((H * W, 3), (60, 60, 80), float)
    left = np.arange(H * W)                             # rays that have hit nothing yet
    length = np.maximum((top.max() - eye[2]) / np.minimum(rays[:, 2], -1e-3), 0.0)
    for _ in range(900):
        if not len(left):
            break
        length[left] += 60.0
        p = eye + rays[left] * length[left, None]
        i, j = np.rint((p[:, 0] + half[0]) / step).astype(int), np.rint((p[:, 1] + half[1]) / step).astype(int)
        on = (i >= 0) & (i < top.shape[0]) & (j >= 0) & (j < top.shape[1])
        i, j = i.clip(0, top.shape[0] - 1), j.clip(0, top.shape[1] - 1)
        high = np.where(on, top[i, j], 0.0)
        new = p[:, 2] <= high
        shade = np.where(high - p[:, 2] > 130, 0.62, 1.0)[:, None]
        image[left[new]] = np.where(on[:, None], colour[i, j] * shade, (200, 40, 160))[new]     # pink: beyond the play area
        left = left[~new]
    image = image.reshape(H, W, 3)
    bar = round(H * 0.1)
    image[:bar], image[-bar:] = 0, 0
    return Image.fromarray(image.clip(0, 255).astype("uint8"))


def main():
    source = json.loads((Path(__file__).parent / "shots.json").read_text(encoding="utf-8"))["source"]
    for name in sys.argv[1:] or source:
        shots, scene = source[name]["Shots"], surface(script_films.FILMS[name]["stand_ins"])
        sheet = Image.new("RGB", (W * 3, (H + 16) * len(shots)), "black")
        pen = ImageDraw.Draw(sheet)
        for i, shot in enumerate(shots):
            # The first frame that is free of the blend from the shot before it.
            for j, t in enumerate((shot["BlendInSeconds"] if i else 0.0, shot["Seconds"] / 2, shot["Seconds"])):
                state = cam.pose(shots, i, t)
                sheet.paste(draw(state, scene), (W * j, (H + 16) * i + 16))
                eye = cam.camera(state)
                pen.text((W * j + 4, (H + 16) * i + 2), f"{name} {i + 1} t={t:.1f}s eye {eye[0]:.0f},{eye[1]:.0f},{eye[2]:.0f}"
                         f" yaw {state[1]:.0f} pitch {state[2] - 70:.0f} arm {state[3]:.0f}", fill="white")
        (OUT / "preview").mkdir(exist_ok=True)
        sheet.save(OUT / "preview" / f"{name}.png")
        print(OUT / "preview" / f"{name}.png")


if __name__ == "__main__":
    main()
