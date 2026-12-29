"""Fixed places of the workshop package in map space (cm, x north, y east). One source for models, placement and tests.

    python plan.py      writes rail_centreline.json, moving_parts.json (and placement.json while nothing better exists)
"""
import json
import math
import os

OUT = "V:/RR_Velbert/workshop/"
BP = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop/"
MILLS = {1: (-4400, -34400, 1800, 3600), 2: (-4400, -30000, 1800, 4000), 3: (-4400, -25700, 1800, 3400)}      # centre, size x, size y
CHIMNEY = (-5700, -27600)
YARD = (-6400, -31000)
WHEEL = dict(at=(-5400, -25200, 235), radius=220, width=120)          # south wall: the camera looks north
HAMMER = (-4500, -24750)
SHED = (-9850, -27700)
CROSSINGS = (-29630, -25400)
SIDING = dict(points=-39900, y0=-37200, y1=-31000, off=430)               # leaves the main line at `points`, runs beside it from y0 to the buffer at y1
KEEP_FREE = [("tank lane", -8050, -6900, -37000, -23500), ("high road", -13600, -11500, -37600, -26000)]
RAIL = [(-9200, -46400), (-9200, -37600), (-9116, -36755), (-8985, -35570), (-8838, -34175), (-8704, -32696), (-8614, -31262), (-8600, -30000), (-8643, -28643), (-8722, -27322),
        (-8878, -26078), (-9157, -24957), (-9600, -24000), (-10187, -23069), (-10856, -22375), (-11998, -21844), (-14000, -21400), (-14899, -21277), (-15994, -21170), (-17246, -21076),
        (-18619, -20995), (-20073, -20925), (-21571, -20864), (-23075, -20812), (-24548, -20768), (-25950, -20728), (-27244, -20693), (-28393, -20661), (-29357, -20630), (-30100, -20600),
        (-33000, -20500), (-39800, -20300)]


def smooth_line(points, step=100.0, passes=60):
    """Even points every `step` cm; corners eased so that a wagon could take them."""
    def even(p, s):
        d = [0.0]
        for a, b in zip(p, p[1:]):
            d.append(d[-1] + math.dist(a, b))
        n, out, k = max(2, int(round(d[-1] / s))), [], 0
        for i in range(n + 1):
            t = d[-1] * i / n
            while k < len(p) - 2 and d[k + 1] < t:
                k += 1
            f = (t - d[k]) / (d[k + 1] - d[k])
            out.append(tuple(a + (b - a) * f for a, b in zip(p[k], p[k + 1])))
        return out
    q = even(points, step)
    for _ in range(passes):
        q = [q[0]] + [tuple((a + 2 * b + c) / 4 for a, b, c in zip(q[i - 1], q[i], q[i + 1])) for i in range(1, len(q) - 1)] + [q[-1]]
    return even(q, step)


def ground():
    """Height function of the finished terrain, or flat until terrain has written it."""
    path = "V:/RR_Velbert/terrain/gen/height.npy"
    prof = "V:/RR_Velbert/terrain/gen/ground_profile.json"
    if not (os.path.exists(path) and os.path.exists(prof)):
        return (lambda x, y: 0.0), False
    import numpy as np
    h, g = np.load(path), json.load(open(prof))["height_grid"]
    (x0, y0), s = g["first"], g["step_cm"]          # rows north to south, columns west to east

    def at(x, y):
        a, b = (x0 - x) / s, (y - y0) / s
        i, j = min(max(int(a), 0), h.shape[0] - 2), min(max(int(b), 0), h.shape[1] - 2)
        u, v = min(max(a - i, 0), 1), min(max(b - j, 0), 1)
        return float((h[i, j] * (1 - u) + h[i + 1, j] * u) * (1 - v) + (h[i, j + 1] * (1 - u) + h[i + 1, j + 1] * u) * v)
    return at, True


def write():
    at, real = ground()
    line = smooth_line(RAIL)
    json.dump(dict(note="Prinz-Wilhelm railway, centre line, every 1 m: x, y, z of the ground in cm", ground_from_terrain=real, points=[[round(x, 1), round(y, 1), round(at(x, y), 1)] for x, y in line]),
              open(OUT + "rail_centreline.json", "w"))
    json.dump(dict(
        note="Map space, cm, x north, y east. Provisional until READY.txt; changes by centimetres only.",
        wheel=dict(actor="VEL_WS_MillWheel", mesh="living: SM_VEL_LIV_MillWheel", axle=list(WHEEL["at"]), axle_direction=[1, 0, 0], radius=WHEEL["radius"], width=WHEEL["width"],
                   side="SOUTH wall of mill 3 (moved 12-28, the camera looks north)", turns="overshot, flume comes from the east: top of the wheel moves west", shaft=dict(to=[-4350, -25200, 235], radius=24, cams=4, cam_reach=52)),
        trip_hammer=dict(pivot=[HAMMER[0], -25020, 150], pivot_axis=[1, 0, 0], helve_along=[0, 1, 0], helve_length=430, head=[HAMMER[0], HAMMER[1] + 40, 118], lift_degrees=11, anvil_top=[HAMMER[0], HAMMER[1] + 40, 85],
                         still_half="posts, anvil block and bearing are in the mill mesh; helve, head and cams are yours"),
        free_spots=dict(forge=[-3850, -24500, 0], bellows=[-3850, -24850, 0], yard_hoist=[-6400, -33600, 0], test_engine=[-6150, -28700, 0], room="1.6 m round each"),
        states=dict(actor_tag="VEL_Mill_3", works=[0], still=[1], hidden=[2]), yard_tag="VEL_Evacuation"), open(OUT + "moving_parts.json", "w"), indent=1)
    a = [dict(label="Mill_%d" % k, **{"class": BP + "BP_VEL_Mill_%d.BP_VEL_Mill_%d_C" % (k, k)}, at=[m[0], m[1], 0], yaw=0, scale=1, ground=True, tags=["VEL_Mill_%d" % k], props={}) for k, m in MILLS.items()]
    for label, (x, y), seat, tags in (("Evacuation", YARD, True, ["VEL_Evacuation"]), ("Chimney", CHIMNEY, True, []), ("GoodsShed", SHED, True, []), ("WorkshopYard", YARD, True, []),
                                      ("Railway", YARD, False, [])):            # the track carries the heights of the ground in its pieces
        a.append(dict(label=label, **{"class": BP + "BP_VEL_%s.BP_VEL_%s_C" % (label, label)}, at=[x, y, 0], yaw=0, scale=1, ground=seat, tags=tags, props={}))
    json.dump(dict(package="workshop", prefix="VEL_WS_", provisional=not os.path.exists(OUT + "READY.txt"), actors=a), open(OUT + "placement.json", "w"), indent=1)
    print(len(line), "rail points, terrain heights:", real)


if __name__ == "__main__":
    write()
