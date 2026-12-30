"""The host's uniform: a copy of the Russian soldier's colour picture, drained of colour, with wet purple stains and veins that spread from neck, back and shoulders over his body.
Places are taken from the soldier's mesh (dump_soldier.py), so a stain runs on over the seams of the picture. Writes Textures/T_PD_HuskSquad_Uniform.png and a copy for the previews."""
import json

import numpy as np
from PIL import Image, ImageFilter

OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/models/"
SIZE = 1024
d = json.load(open(OUT + "Hosts/Soldier.json"))["lods"][0]
p, f, uv = np.array(d["points"]) / 100, np.array(d["faces"]), np.array(d["uvs"]).reshape(-1, 3, 2) * SIZE
place, hit = np.zeros((SIZE, SIZE, 3), np.float32), np.zeros((SIZE, SIZE), bool)
for t, q in zip(p[f], uv):
    lo, hi = np.floor(q.min(0) - 1).astype(int), np.ceil(q.max(0) + 1).astype(int)
    x, y = np.meshgrid(np.arange(lo[0], hi[0] + 1), np.arange(lo[1], hi[1] + 1))
    a, b, c = q
    area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    if abs(area) < 1e-9:
        continue
    v = ((x + .5 - a[0]) * (c[1] - a[1]) - (y + .5 - a[1]) * (c[0] - a[0])) / area
    w = ((b[0] - a[0]) * (y + .5 - a[1]) - (b[1] - a[1]) * (x + .5 - a[0])) / area
    inside = (v >= -.03) & (w >= -.03) & (v + w <= 1.03)
    yy, xx = y[inside] % SIZE, x[inside] % SIZE
    place[yy, xx] = (a * 0)[0] + t[0] + v[inside][:, None] * (t[1] - t[0]) + w[inside][:, None] * (t[2] - t[0])
    hit[yy, xx] = True
print("covered", hit.mean().round(3))


def noise(q, scale, seed):
    """Smooth noise in space, 0 to 1."""
    r = np.random.default_rng(seed)
    out = np.zeros(q.shape[:-1])
    for _ in range(24):
        out += np.sin(q @ (r.normal(size=3) * scale) + r.uniform(0, 6.3))
    return np.clip(.5 + out / 14, 0, 1)


smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
grip = np.minimum(np.linalg.norm((place - [0, -.10, 1.52]) * [1, 1, .85], axis=-1), .16 + np.linalg.norm((np.abs(place) * [1, 0, 0] + place * [0, 1, 1]) - [.12, 0, .86], axis=-1))
far = grip + .22 * (noise(place, 14, 1) - .5) + .10 * (noise(place, 45, 2) - .5)
soaked = smooth(.52, .16, far)
veins = np.maximum(smooth(.055, .0, np.abs(noise(place, 17, 3) - .5)), .8 * smooth(.06, .0, np.abs(noise(place, 34, 4) - .5))) * smooth(.95, .35, far)
image = Image.open(OUT + "Hosts/T_RussianSoldierAtlas_Diffuse.png").convert("RGB").resize((SIZE, SIZE), Image.LANCZOS)
c = (np.asarray(image, np.float32) / 255) ** 2.2
grey = (c @ [.30, .59, .11])[..., None]
c = (.45 * c + .55 * grey) * [.80, .76, .80]                                      # drained: grey cloth, grey skin
wet = .10 * np.tanh(grey / .10) * [.36, .12, .42] + np.array([.007, .002, .009])      # soaked cloth is dark, the pale straps too
c = c * (1 - .88 * soaked[..., None]) + .88 * soaked[..., None] * wet
c = c * (1 - .65 * veins[..., None]) + .65 * veins[..., None] * np.array([.040, .006, .050])
c = np.where(hit[..., None], c, (.4 * c + .6 * grey) * .8)
out = Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8))
out.save(OUT + "Textures/T_PD_HuskSquad_Uniform.png")
out.save(OUT + "Hosts/Husk_Uniform.png")
