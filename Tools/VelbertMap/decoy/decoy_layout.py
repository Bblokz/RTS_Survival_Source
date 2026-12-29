"""Numbers of the three lies, from decoy_C.layout.json / gen_decoy.fake(). One place for Blender, Unreal and the other agents.

Unreal axes everywhere here: x = north, y = east, centimetres, map space; "local" = relative to the lie's centre.
"""
import json
import math
import os

HILL = 900.0
GAUGE = 100.0          # between the inner faces of the rail heads
RAIL_TOP = 24.0        # above the hill
S = {1: 0.78, 2: 0.78, 3: 0.62}
CENTRE = {1: (-400.0, -10800.0), 2: (4200.0, 11200.0), 3: (11000.0, 32000.0)}
RING_E, RING_N = 8000.0, 5500.0
# gen_decoy.fake(): (east, north, length east, depth north) in metres before scaling
PLOTS = {1: (-34, 17, 44, 19), 2: (-32, -20, 38, 17), 3: (22, -26, 34, 14), 4: (36, 12, 30, 30)}
CHIMNEYS = ((2, 26), (10, 26), (18, 26))
# Which kind of hall stands on which plot: the three lies are three different works.
KINDS = {1: {1: "saw", 2: "rolling", 3: "crane"}, 2: {1: "rolling", 2: "crane", 3: "saw"}, 3: {1: "crane", 2: "saw", 3: "rolling"}}
WAGONS = {1: ((-13, 0), (-6.5, 2), (9, 1)), 2: ((-9, 1), (4, 0), (10.5, 2)), 3: ((-8, 2), (3, 1))}     # (east along the siding from its middle in metres, kind)
SIDING = (-41.0, -25.0, 30.0)                                                    # north, from east, to east (metres before scaling)
PARK = (2.90, 3.30)    # angle span (radians, from east towards north) where the train of `living` stands in state 0


def fall_angle(lie, i):
    """Where chimney i falls: radians from east towards north. Never over the track (clearance.py): the burning train still runs."""
    return math.radians({1: (30, 270, 225), 2: (285, 135, 150), 3: (270, 135, 240)}[lie][i])


def plot(lie, n):
    e, no, le, de = PLOTS[n]
    s = S[lie] * 100
    cx, cy = CENTRE[lie]
    return {"at": [cx + no * s, cy + e * s, HILL], "local": [no * s, e * s], "size_ns": de * s, "size_ew": le * s}


def ring(lie, n=144):
    s = S[lie]
    return [(math.sin(a) * RING_N * s, math.cos(a) * RING_E * s) for a in (2 * math.pi * i / n for i in range(n))]


def track_file():
    out = {"by": "decoy", "status": "PROPOSAL of 12-28. No answer from `living` = accepted when the rails are modelled; objections: V:/RR_Velbert/living/reply_decoy.md", "axes": "Unreal, cm, map space: x north, y east, z up. Yaw = Unreal yaw of the driving direction.",
           "gauge_cm": GAUGE, "rail_top_above_hill_cm": RAIL_TOP, "rail_head_width_cm": 6.0, "sleeper_length_cm": 180.0, "sleeper_spacing_cm": 65.0,
           "direction": "points run anticlockwise seen from above with north up (east end first, then north)", "closed": True, "height": "z of the track = z of the actor tagged VEL_Lie_<n> (seated on the ground) + rail_top_above_hill_cm; the hilltop is meant to be flat (+900)",
           "who": "decoy builds ballast, sleepers, rails, bumps in the track and two still wagons on a dead siding INSIDE the ring (never on it). "
                  "living builds the engine and wagons that run and their state 0 / 1 / 2 looks. Keep the train inside 260 cm width and 330 cm height.",
           "parking": {"angle_from": PARK[0], "angle_to": PARK[1], "note": "angle a: north = sin(a)*rx_north, east = cos(a)*rx_east. West end, where the layout shows three wagons."},
           "lies": {}}
    for lie in (1, 2, 3):
        cx, cy = CENTRE[lie]
        s = S[lie]
        pts = []
        length = 0.0
        loop = ring(lie)
        for i, (x, y) in enumerate(loop):
            x2, y2 = loop[(i + 1) % len(loop)]
            x0, y0 = loop[i - 1]
            pts.append({"x": round(cx + x, 1), "y": round(cy + y, 1), "z_above_lie_actor": RAIL_TOP, "yaw": round(math.degrees(math.atan2(y2 - y0, x2 - x0)), 2), "s": round(length, 1)})
            length += math.hypot(x2 - x, y2 - y)
        out["lies"][str(lie)] = {"train_tag": "VEL_Train_%d" % lie, "centre": [cx, cy, HILL], "rx_north": RING_N * s, "rx_east": RING_E * s,
                                 "smallest_radius_cm": round((RING_N * s) ** 2 / (RING_E * s), 1), "length_cm": round(length, 1), "points": pts}
    return out


if __name__ == "__main__":
    path = "V:/RR_Velbert/decoy/ring_track.json"
    json.dump(track_file(), open(path, "w"), indent=1)
    t = track_file()["lies"]
    print({k: (v["length_cm"], v["smallest_radius_cm"]) for k, v in t.items()}, os.path.getsize(path))
    for lie in S:
        print(lie, {n: plot(lie, n) for n in PLOTS})
