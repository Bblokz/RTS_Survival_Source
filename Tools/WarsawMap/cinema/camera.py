"""Camera of a mission camera tour in map coordinates, and the ground and buildings of the Warsaw layout.

Mirrors FCameraTourMath with bPawnFollowsFocus on: the arm looks 70 degrees down, a shot's pitch is added to that, the arm
length is the real distance to the focus, and the field of view is the pawn camera's 90 degrees.
"""
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
LAYOUT = ROOT / "MapDesigner/Warsaw/warsaw_C.layout.json"
ARM_PITCH = -70.0       # RTS_BP_CameraPawn spring arm
FOV = 90.0              # RTS_BP_CameraPawn camera, horizontal
ASPECT = 16 / 9
UPPER, LOW, BED, ISLAND = 1200.0, 0.0, -300.0, -100.0   # WarsawBuild.md, section 2
# Assumed heights above the ground, cm. check_on_map.py measures the real ones.
RUIN, HEIGHTS = 1800.0, {"prudential": 4500, "central": 1800, "palm": 1100, "steamer": 1200, "church": 4500, "station_e": 1300,
                         "castle": 2200, "theatre": 2000, "brewery_hall": 3500, "brewery_malt": 1800, "power_hall": 2200,
                         "power_boiler": 4500, "silo_block": 2600, "barracks_n": 1300}
LOOKS = {"mound": 700, "hull": 500, "house": 1700}
WALL = 1000.0


def ease(t):
    t = min(max(t, 0.0), 1.0)
    return 0.5 - 0.5 * math.cos(math.pi * t)


def turn(a, b, t):
    return a + ((b - a + 180) % 360 - 180) * t


def lerp(a, b, t):
    return a + (b - a) * t


def move(shot, seconds):
    """The shot's own pose, without the blend from the shot before it: focus, yaw, pitch, arm."""
    t = ease(seconds / shot["Seconds"])
    focus = [lerp(shot["FocusStart"][k], shot["FocusEnd"][k], t) for k in "XYZ"]
    return (focus, turn(shot["YawStart"], shot["YawEnd"], t), lerp(shot["PitchStart"], shot["PitchEnd"], t),
            lerp(shot["ArmLengthStart"], shot["ArmLengthEnd"], t))


def pose(shots, index, seconds):
    """Pose with the blend from the end of the shot before it. Shot 0 blends from the player, so its blend is cut."""
    own = move(shots[index], seconds)
    into = shots[index]["BlendInSeconds"]
    if index == 0 or into <= 0 or seconds >= into:
        return own
    old, t = pose(shots, index - 1, shots[index - 1]["Seconds"]), ease(seconds / into)
    return ([lerp(x, y, t) for x, y in zip(old[0], own[0])], turn(old[1], own[1], t), lerp(old[2], own[2], t), lerp(old[3], own[3], t))


def axes(yaw, pitch):
    y, p = math.radians(yaw), math.radians(ARM_PITCH + pitch)
    forward = (math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), math.sin(p))
    return forward, (-math.sin(y), math.cos(y), 0.0), (-math.sin(p) * math.cos(y), -math.sin(p) * math.sin(y), math.cos(p))


def camera(state):
    focus, yaw, pitch, arm = state
    forward = axes(yaw, pitch)[0]
    return tuple(focus[i] - forward[i] * arm for i in range(3))


def ray(state, sx, sy):
    """Direction through a screen position, -1..1 on both axes."""
    (f, r, u), half = axes(state[1], state[2]), math.tan(math.radians(FOV / 2))
    return [f[i] + r[i] * sx * half + u[i] * sy * half / ASPECT for i in range(3)]


def ground(state, sx, sy, height=0.0):
    """Point under a screen position on a level plane, or None when it looks over the horizon."""
    eye, d = camera(state), ray(state, sx, sy)
    if d[2] > -1e-3:
        return None
    k = (height - eye[2]) / d[2]
    return eye[0] + d[0] * k, eye[1] + d[1] * k


def rect(at, size, yaw=0.0):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return [(at[0] + dx * c - dy * s, at[1] + dx * s + dy * c)
            for dx, dy in ((-size[0] / 2, -size[1] / 2), (size[0] / 2, -size[1] / 2),
                           (size[0] / 2, size[1] / 2), (-size[0] / 2, size[1] / 2))]


def inside(point, polygon):
    hit = False
    for (x1, y1), (x2, y2) in zip(polygon, polygon[1:] + polygon[:1]):
        if (y1 > point[1]) != (y2 > point[1]) and point[0] < (x2 - x1) * (point[1] - y1) / (y2 - y1) + x1:
            hit = not hit
    return hit


DATA = json.loads(LAYOUT.read_text(encoding="utf-8"))
CLIFF = DATA["mission"]["cliff"]                       # x, y of the upper edge, y of the foot
SHAPES = {r["id"]: r.get("polygon") for r in DATA["regions"]}


def height(x, y):
    """Ground height of the layout: upper city, escarpment, river road, river bed with the island. Ramps are left out."""
    rows = CLIFF
    x = min(max(x, rows[0][0]), rows[-1][0])
    i = min(int((x - rows[0][0]) // (rows[1][0] - rows[0][0])), len(rows) - 2)
    t = (x - rows[i][0]) / (rows[i + 1][0] - rows[i][0])
    top, foot = (lerp(rows[i][k], rows[i + 1][k], t) for k in (1, 2))
    if y <= top:
        return UPPER
    if y < foot:
        return UPPER * (foot - y) / (foot - top)
    if inside((x, y), SHAPES["island"]):
        return ISLAND
    return BED if inside((x, y), SHAPES["river_bed"]) else LOW


def blocks():
    """Everything with a height: (id, footprint polygon, bottom, top). Walls are cut into their straight pieces."""
    out = []
    for region in DATA["regions"]:
        name, look = region["id"], region.get("look")
        tall = HEIGHTS.get(name) or LOOKS.get(look) or (RUIN if look in ("ruin", "ruin_hard") else None)
        if not tall:
            continue
        shape = region.get("polygon") or rect(region["rect"]["at"], region["rect"]["size"], region["rect"].get("yaw", 0))
        middle = [sum(p[k] for p in shape) / len(shape) for k in (0, 1)]
        low = height(*middle)
        out.append((name, [tuple(p) for p in shape], low, low + tall))
    for path in DATA["paths"]:
        if path["kind"] != "wall":
            continue
        for a, b in zip(path["points"], path["points"][1:]):
            long, middle = math.dist(a, b), [(a[k] + b[k]) / 2 for k in (0, 1)]
            yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
            out.append((path["id"], rect(middle, (long, path["width"]), yaw), UPPER, UPPER + WALL))
    return out
