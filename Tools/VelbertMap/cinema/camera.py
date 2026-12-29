"""Camera of a mission camera tour in map coordinates, and the ground and buildings of the Velbert layout.

Mirrors FCameraTourMath with bPawnFollowsFocus on: the arm looks 70 degrees down, a shot's pitch is added to that, the arm
length is the real distance to the focus, and the field of view is the pawn camera's 90 degrees.
"""
import json
import math
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
OUT = Path("V:/RR_Velbert/cinema")      # reports, pictures, silent sounds
LAYOUT = ROOT / "MapDesigner/MissionIdeas/decoy/decoy_C.layout.json"
ARM_PITCH = -70.0       # RTS_BP_CameraPawn spring arm
FOV = 90.0              # RTS_BP_CameraPawn camera, horizontal
ASPECT = 16 / 9
VALLEY, HILL, BED = 0.0, 900.0, -800.0      # VelbertBuild.md, section 2
# Assumed heights above the ground, cm, by the name or label in the layout. check_on_map.py measures the real ones.
HEIGHTS = {"dummy hall": 900, "hammer mill": 1100, "felt gasometer": 1200, "control bunker": 400, "chimney": 2200, "tower": 2000,
           "ruin": 800, "boulder": 200}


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


def outside(point, polygon):
    """Distance to a polygon, 0 inside it."""
    if inside(point, polygon):
        return 0.0
    best = math.inf
    for (x1, y1), (x2, y2) in zip(polygon, polygon[1:] + polygon[:1]):
        dx, dy = x2 - x1, y2 - y1
        t = min(max(((point[0] - x1) * dx + (point[1] - y1) * dy) / (dx * dx + dy * dy or 1.0), 0.0), 1.0)
        best = min(best, math.hypot(point[0] - x1 - dx * t, point[1] - y1 - dy * t))
    return best


DATA = json.loads(LAYOUT.read_text(encoding="utf-8"))
PADS = [(pad["height_m"] * 100.0, pad["blend_m"] * 100.0, pad["polygon"],
         [f([p[k] for p in pad["polygon"]]) for f in (min, max) for k in (0, 1)]) for pad in DATA["elevation"]["pads"]]
SPANS = [f for f in DATA["features"] if f["kind"] == "ramp" and f.get("span")]
RAMPS = [f for f in DATA["features"] if f["kind"] == "ramp" and not f.get("span")]


def _along(point, feature):
    """How far along a ramp or bridge a point lies (0..1), or None beside it."""
    (x1, y1), (x2, y2) = feature["ends"]
    dx, dy = x2 - x1, y2 - y1
    long = math.hypot(dx, dy)
    t = ((point[0] - x1) * dx + (point[1] - y1) * dy) / long ** 2
    side = abs((point[0] - x1) * dy - (point[1] - y1) * dx) / long
    return t if 0 <= t <= 1 and side <= feature["width"] / 2 else None


def height(x, y):
    """Ground height of the layout: bridge decks, then ramps and stairs, then hills, massifs and ravines with their blend."""
    for feature in SPANS:
        if _along((x, y), feature) is not None:
            return VALLEY
    for feature in RAMPS:
        t = _along((x, y), feature)
        if t is not None:
            return lerp(*feature["heights_m"], t) * 100
    best = 0.0
    for high, blend, shape, (x1, y1, x2, y2) in PADS:
        if x1 - blend <= x <= x2 + blend and y1 - blend <= y <= y2 + blend:
            here = high * (1 - ease(min(outside((x, y), shape) / blend, 1.0)))
            best = here if abs(here) > abs(best) else best
    return best


def blocks():
    """Everything with a height: (name, footprint polygon, bottom, top)."""
    out = []
    for region in DATA["regions"]:
        name, shape = region["id"], region.get("polygon")
        tall = HEIGHTS.get(region.get("label")) or HEIGHTS.get(re.sub(r"_\d+$", "", name))
        if not tall or not shape:
            continue
        low = height(*[sum(p[k] for p in shape) / len(shape) for k in (0, 1)])
        out.append((name, [tuple(p) for p in shape], low, low + tall))
    return out
