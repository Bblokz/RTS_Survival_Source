"""Camera of a co-op film shot in map coordinates, plus a CPU block-out preview of what it sees.

Mirrors FCameraTourMath (GetShotPose, GetPawnLocation) and UCoopFilmScene: the pawn hangs at PAWN_Z, the arm looks
70 degrees down, a shot's pitch is added to that, and the field of view is the pawn camera's 90 degrees.
"""
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
LAYOUT = ROOT / "MapDesigner/ParisCoop/paris_A.layout.json"
PAWN_Z = 23.47          # UCoopFilmScene::CaptureView, AuthoredPawnHeight
ARM_PITCH = -70.0       # RTS_BP_CameraPawn spring arm
FOV = 90.0              # RTS_BP_CameraPawn camera, horizontal
ASPECT = 16 / 9
BED_Z = -480.0
RUIN_Z = 1500.0         # assumed height of an ordinary ruin; the terrain owner may build higher
HEIGHTS = {"arc_mass": 3400, "inv_dome": 3200, "inv_wall_w": 800, "inv_wall_e": 800, "ecole": 1400,
           "chaillot_w": 1400, "leg_1": 3500, "leg_2": 3500, "leg_3": 3500, "leg_4": 3500}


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


def blend(a, b, t):
    return ([lerp(x, y, t) for x, y in zip(a[0], b[0])], turn(a[1], b[1], t), lerp(a[2], b[2], t),
            lerp(a[3], b[3], t))


def pose(shots, index, seconds):
    """Pose with the blend from the end of the shot before it. Shot 0 blends from the player, so its blend is cut."""
    own = move(shots[index], seconds)
    into = shots[index]["BlendInSeconds"]
    if index == 0 or into <= 0 or seconds >= into:
        return own
    return blend(pose(shots, index - 1, shots[index - 1]["Seconds"]), own, ease(seconds / into))


def axes(yaw, pitch):
    y, p = math.radians(yaw), math.radians(ARM_PITCH + pitch)
    forward = (math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), math.sin(p))
    right = (-math.sin(y), math.cos(y), 0.0)
    up = (-math.sin(p) * math.cos(y), -math.sin(p) * math.sin(y), math.cos(p))
    return forward, right, up


def camera(state):
    focus, yaw, pitch, arm = state
    forward = axes(yaw, pitch)[0]
    slide = (focus[2] - PAWN_Z) / forward[2]
    return tuple((focus[i] if i < 2 else PAWN_Z) - (forward[i] * slide if i < 2 else 0) - forward[i] * arm
                 for i in range(3))


def project(point, eye, frame):
    """Screen position, -1..1 on both axes, or None behind the camera."""
    forward, right, up = frame
    d = [point[i] - eye[i] for i in range(3)]
    depth = sum(d[i] * forward[i] for i in range(3))
    if depth < 50:
        return None
    half = math.tan(math.radians(FOV / 2))
    return (sum(d[i] * right[i] for i in range(3)) / depth / half,
            sum(d[i] * up[i] for i in range(3)) / depth / half * ASPECT, depth)


def ground(state, sx, sy, height=0.0):
    """Ground point under a screen position, or None when it looks over the horizon."""
    eye, (forward, right, up) = camera(state), axes(state[1], state[2])
    half = math.tan(math.radians(FOV / 2))
    ray = [forward[i] + right[i] * sx * half + up[i] * sy * half / ASPECT for i in range(3)]
    if ray[2] > -1e-3:
        return None
    k = (height - eye[2]) / ray[2]
    return eye[0] + ray[0] * k, eye[1] + ray[1] * k


def rect(at, size, yaw=0.0):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return [(at[0] + dx * c - dy * s, at[1] + dx * s + dy * c)
            for dx, dy in ((-size[0] / 2, -size[1] / 2), (size[0] / 2, -size[1] / 2),
                           (size[0] / 2, size[1] / 2), (-size[0] / 2, size[1] / 2))]


def layout():
    return json.loads(LAYOUT.read_text(encoding="utf-8"))


def blocks(data):
    """Everything with a height: (id, footprint polygon, height)."""
    out = []
    for region in data["regions"]:
        look = region.get("look")
        if region["id"] not in HEIGHTS and look not in ("ruin", "ruin_hard"):
            continue
        shape = region.get("polygon") or rect(region["rect"]["at"], region["rect"]["size"], region["rect"].get("yaw", 0))
        out.append((region["id"], [tuple(p) for p in shape], HEIGHTS.get(region["id"], RUIN_Z)))
    return out


def inside(point, polygon):
    hit = False
    for (x1, y1), (x2, y2) in zip(polygon, polygon[1:] + polygon[:1]):
        if (y1 > point[1]) != (y2 > point[1]) and point[0] < (x2 - x1) * (point[1] - y1) / (y2 - y1) + x1:
            hit = not hit
    return hit


def feature(data, name):
    return next(f for f in data["features"] if f["id"] == name)
