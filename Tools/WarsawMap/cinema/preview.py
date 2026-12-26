"""Draw a storyboard of the films from the measured map. CPU only, no Unreal.

    python -X utf8 -B preview.py [film ...]      # Saved/Warsaw/cinema/<film>.png: start, middle and end of every shot

Needs Saved/Warsaw/cinema/surface.json from check_on_map.py: what lies on top every 2 m. Everything is a column up to that height, so
bridges and wires look solid, and things without collision (smoke, trees) are missing.
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

import camera as cam

OUT = cam.ROOT / "Saved/Warsaw/cinema"
W, H = 480, 270
COLOURS = {"WAR_CIT": (160, 70, 52), "WAR_VLT": (232, 214, 160), "WAR_POC": (120, 150, 190), "WAR_TEN": (140, 130, 120), "WAR_LMK": (186, 120, 150),
           "WAR_ESC": (150, 122, 84), "WAR_RIV": (90, 120, 130), "WAR_LRV": (110, 130, 120), "WAR_DEA": (150, 90, 180), "CITY": (100, 112, 84),
           "RES": (90, 200, 120)}
UPPER, LOW, BED = (128, 122, 112), (112, 108, 104), (176, 160, 124)
HQ = (9500, 30500)


def surface():
    data = json.loads((OUT / "surface.json").read_text(encoding="utf-8"))
    shape = [2 * half // data["step"] + 1 for half in data["half"]]
    top, owner = np.array(data["heights"], float).reshape(shape), np.array(data["owners"]).reshape(shape)
    kinds = [next((np.array(c) for key, c in COLOURS.items() if name.startswith(key)), None) for name in data["names"]]
    colour = np.where(top[..., None] > 700, UPPER, np.where(top[..., None] > -60, LOW, BED)).astype(float)
    for number, kind in enumerate(kinds):
        if kind is not None:
            colour[owner == number] = kind
    i, j = (round((HQ[k] + data["half"][k]) / data["step"]) for k in (0, 1))
    top[i - 4:i + 5, j - 4:j + 5], colour[i - 4:i + 5, j - 4:j + 5] = 900, (70, 120, 220)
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
    scene = surface()
    source = json.loads((Path(__file__).parent / "shots.json").read_text(encoding="utf-8"))["source"]
    for name in sys.argv[1:] or source:
        shots = source[name]["Shots"]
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
        sheet.save(OUT / f"{name}.png")
        print(OUT / f"{name}.png")


if __name__ == "__main__":
    main()
