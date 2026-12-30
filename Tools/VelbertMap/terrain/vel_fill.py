"""Weak lights in the moon shadow at the feet of the walls, only where routes pass: there soldiers were nothing but their red rings (critic, round 4).
No shadows, no shine, off beyond 140 m. Not the sky light: that would lift the whole night.   python vel_fill.py  ->  <gen>/fill.json; place() in the editor."""
import json
import math
import os

HAND = [(8600.0, -3800.0)]                              # fought over without a route: the foot of hill 1 at ravine 1
INTENSITY, RADIUS, UP = 1.5, 1350.0, 520.0              # linear falloff, so the number compares with the moon's 3.0 lux. Tried in the game in round 8 (V:/RR_Velbert/main/fill.jpg): at 0.42 only the rings show, from 2.0 on the grass gets a pale patch


def find():
    import numpy as np
    import vel_light
    import vel_terrain_gen as tg
    g = tg.Gen()
    g.build_heights()
    z = np.load(tg.OUT + "/height.npy")
    moon = vel_light.PLAN["moon"]
    fx, fy, rise = math.cos(math.radians(moon["yaw"])), math.sin(math.radians(moon["yaw"])), math.tan(math.radians(-moon["pitch"]))
    rows, cols = np.meshgrid(np.arange(tg.VX), np.arange(tg.VY), indexing="ij")
    dark = np.zeros(tg.SHAPE, bool)
    for t in range(1, 22):                                   # towards the moon, metre by metre; rows run from north to south
        r, c = np.clip(np.round(rows + fx * t).astype(int), 0, tg.VX - 1), np.clip(np.round(cols - fy * t).astype(int), 0, tg.VY - 1)
        dark |= z[r, c] + 150.0 * (z[r, c] > z + 300.0) > z + 100.0 * t * rise + 30.0
    with open(tg.OUT + "/nav_ways.json") as handle:
        ways, lines = json.load(handle), []

    def walk(o):
        if isinstance(o, dict):
            for v in o.values():
                walk(v)
        elif isinstance(o, list) and len(o) > 1 and all(isinstance(q, (list, tuple)) and len(q) >= 2 and isinstance(q[0], (int, float)) and isinstance(q[1], (int, float)) for q in o):
            lines.append(np.array([[q[0], q[1]] for q in o], float))
        elif isinstance(o, list):
            for v in o:
                walk(v)
    walk(ways)
    dark &= (g.deep < 0.05) & (g.d_out <= 0)                  # a route over a bridge is not in the ravine below it
    # the walls of heath throw longer shadows than the step in the ground alone: one more metre and a half
    spots = []
    for l in lines:
        for a, b in zip(l[:-1], l[1:]):
            k = max(int(np.hypot(*(b - a)) / 200.0), 1)
            spots += [tuple(a + (b - a) * i / k) for i in range(k)]
    spots = np.unique(np.round(np.array(spots) / 200.0), axis=0) * 200.0
    r, c = np.round((tg.SIZE_X / 2.0 - spots[:, 0]) / 100.0).astype(int), np.round((spots[:, 1] + tg.SIZE_Y / 2.0) / 100.0).astype(int)
    from scipy import ndimage
    way = np.ones(tg.SHAPE, bool)
    way[np.clip(r, 0, tg.VX - 1), np.clip(c, 0, tg.VY - 1)] = False
    beside = np.minimum.reduce([np.hypot(g.X - x, g.Y - y) for x, y in HAND]) < 1400.0
    beside |= ndimage.distance_transform_edt(way) < 10.0       # soldiers walk and take cover up to 10 m beside the route
    cells = np.argwhere(dark & beside)
    left = np.stack([tg.SIZE_X / 2.0 - 100.0 * cells[:, 0], 100.0 * cells[:, 1] - tg.SIZE_Y / 2.0], -1)[::3]
    print("route points %d, shadow of a wall beside them %d m2" % (len(spots), len(cells)))
    out = []
    while len(left):                                         # the point that covers most of the rest
        near = (np.hypot(left[:, None, 0] - left[None, :, 0], left[:, None, 1] - left[None, :, 1]) < 850.0)
        i = int(near.sum(1).argmax())
        if near[i].sum() < 14:                               # less than 40 m2: not worth a light
            break
        x, y = left[near[i]].mean(0)
        out.append([round(float(x)), round(float(y)), round(float(z[int(round((tg.SIZE_X / 2.0 - x) / 100.0)), int(round((y + tg.SIZE_Y / 2.0) / 100.0))]), 1), int(near[i].sum())])
        left = left[~near[i]]
    with open(tg.OUT + "/fill.json", "w") as handle:
        json.dump(out, handle)
    print("fill lights: %d" % len(out), out[:60])


def place():
    import unreal
    import vel_common as pc
    pc.require_map()
    pc.clear_prefix("FILL_VEL_")
    with open(pc.GEN + "fill.json") as handle:
        spots = json.load(handle)
    for i, (x, y, z, _) in enumerate(spots):
        actor = pc.spawn(unreal.PointLight, x, y, z + UP, 0.0, "FILL_VEL_%03d" % i, pc.FOLDER + "Fill")
        light = actor.point_light_component
        light.set_mobility(unreal.ComponentMobility.MOVABLE)
        for key, value in dict(use_inverse_squared_falloff=False, light_falloff_exponent=1.6, intensity=INTENSITY, attenuation_radius=RADIUS, light_color=unreal.Color(r=158, g=194, b=255, a=255), cast_shadows=False,
                               specular_scale=0.0, affects_world=True, max_draw_distance=14000.0, max_distance_fade_range=2500.0, volumetric_scattering_intensity=0.0).items():
            light.set_editor_property(key, value)
    pc.log("fill lights %d" % len(spots))


if __name__ == "__main__":
    find()
