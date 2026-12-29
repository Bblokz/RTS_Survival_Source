"""The movements of the spines, second round (29 Dec): the strips of spine_clips.py with new rows. Meshes, columns and textures stay as they are.

    python moves.py            writes Saved/PurpleFaction/units/spines/strips/<Name>_strip.npz and T_PD_<Name>_Pose.exr, checks joints and bounds

Old frames keep their numbers, new clips stand behind them. PurpleDeathSpine.cpp (namespace PurpleDeathSpine) has the same numbers: change both.
Then: bash apply_moves.sh (imports the strips, sets the frame numbers and the boxes).

| Mesh | Changed in place | New |
|---|---|---|
| Lancet | Stab 0-9 slams shut harder | Prick 58-82 (the warning: tips pierce the skin, draw back), Grip 83-170 (they clench, strain, grope, let go) |
| Tusk | - | Knock 82-157 (three thrusts from below, with the three knocks of the sound), Grind 158-308 (three uneven heaves under the hull) |
| Scythe | Recover 216-246 swings past and settles | Idle 322-562 loop, 8 s, only its first pose is the rest; Hurt 563, one pose |
| Quill | Contract shakes until the rattle stops, Recover kicks back after the throw | Idle 322-562 loop; Hurt 563 |
"""
import json
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from old_clips import SOURCE, clips, rig  # noqa: E402

OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/spines/strips/"
smooth, v3 = clips.smoothstep, clips.v3
IDLE = 240
LANCET = dict(prick=(58, 82), grip=(83, 170))
TUSK = dict(knock=(82, 157), grind=(158, 308))
STAND = dict(idle=(322, 562), hurt=563)


def keys(x, rows, t):
    """Smooth through key numbers, at rest in every turning point."""
    return rig.pchip(x, np.asarray(rows, float).reshape(len(x), -1), np.full(np.asarray(rows, float).reshape(len(x), -1).shape[1], float(t)))


def bump(t, start, length):
    """0 -> 1 -> 0 without a jerk."""
    u = np.clip((t - start) / length, 0, 1)
    return np.sin(math.pi * u) ** 2


def joined(old, poses, replaced=()):
    """The old strip with some frames replaced and new ones behind it."""
    new = rig.Strip(old.rest, old.dir, poses) if poses else None
    s = rig.Strip.__new__(rig.Strip)
    s.rest, s.dir = old.rest, old.dir
    for name in ("p", "w", "swing", "scale"):
        field = getattr(old, name).copy()
        for first, part in replaced:
            field[first:first + part.frames] = getattr(part, name)
        setattr(s, name, np.concatenate([field, getattr(new, name)]) if new is not None else field)
    s.frames = len(s.p)
    return s


# ------------------------------------------------------------------------------------------------ lancet
def lancet(letter):
    # the feet of the thorns stand in the built strip: rest = foot, the inner side = towards the pivot (as in generate_spines.lancet)
    z = np.load(SOURCE + "Work/Lancet_%s_strip.npz" % letter)
    old = load(z)
    count = next((n for n in range(8) if np.allclose(old.rest[n], 0)), 8)
    feet = old.rest[:count]
    heights = -(old.p[0, :count, 2]) - .45
    order = np.argsort([(i * 7) % count for i in range(count)])
    inner = []
    for n in range(count):                                                               # the axis it leaned round in the splayed frame 2
        w = old.w[1, n]
        axis = -w / max(np.linalg.norm(w), 1e-9)                                         # splayed = -24 degrees round cross(up, inner)
        inner.append(math.degrees(math.atan2(-axis[0], axis[1])))

    def pose(up, lean, twist, skin):
        q = rig.Pose()
        for n in range(count):
            axis = np.cross(v3(0, 0, 1), clips.polar(1, inner[n]))
            q.p[n] = v3(feet[n][0], feet[n][1], up[n])
            q.r[n] = rig.rot_axis(axis, math.radians(lean[n])) @ rig.rot_z(math.radians(twist[n]))
            q.p[n + 8] = v3(feet[n][0], feet[n][1], skin[n])
            q.r[n + 8] = rig.rot_axis(axis, math.radians(lean[n] * .3))
        return q

    late = [float(np.where(order == n)[0][0]) / max(count - 1, 1) for n in range(count)]
    # ---- Prick: one after the other pierces the swelling skin, feels, and draws back below it before all break out at once
    prick = []
    for f in range(25):
        up, lean, twist, skin = [], [], [], []
        for n in range(count):
            t = f - 6.5 * late[n]
            deep = heights[n] + .45
            tip = float(keys([0, 7, 10, 12.5, 15.5, 17, 24], [-deep, -deep, -heights[n] + .78, -heights[n] + .60, -heights[n] + .70, -heights[n] + .30, -deep], min(t, 24) if f < 24 else 24)[0])
            up.append(tip)
            lean.append(float(keys([0, 8, 11, 14, 20, 24], [-24, -24, -8, -14, -24, -24], np.clip(t, 0, 24))[0]))
            twist.append(12 * math.sin(t * .9 + n) * bump(t, 8, 9))
            skin.append(-.5)
        prick.append(pose(up, lean, twist, skin))
    # ---- Stab: as before up to the hit, then they slam shut like a jaw and spring back
    stab = []
    for f in range(10):
        up, lean, twist, skin = [], [], [], []
        for n in range(count):
            t = f - 1.3 * late[n] if f < 9 else 9
            deep = heights[n] + .45
            up.append(float(keys([0, .4, 3.0, 4.6, 7.0, 9], [-deep, -deep, -.02 * heights[n], .16, -.10, 0], t)[0]))
            lean.append(float(keys([0, 2.6, 5.4, 7.4, 9], [-24, -24, 15, 6, 0], t)[0]))
            twist.append(0)
            skin.append(float(keys([0, 1.2, 3.4, 6, 9], [-.5, -.3, .14, 0, 0], t)[0]))
        stab.append(pose(up, lean, twist, skin))
    # ---- Grip: 2.9 s. Shut, strain, open and grope, shut harder, let go. The last pose is the first one: Retract starts from there
    grip = []
    first, last = LANCET["grip"]
    for f in range(last - first + 1):
        up, lean, twist, skin = [], [], [], []
        for n in range(count):
            own = 3.0 * late[n]
            t = np.clip(f - own * bump(f, 0, 87), 0, 87)
            a = 1 + .22 * math.sin(n * 2.4)
            lean.append(a * float(keys([0, 6, 11, 24, 31, 40, 45, 60, 72, 87], [0, 11, 9, 13, -7, -10, 15, 11, 4, 0], t)[0])
                        + 1.3 * math.sin(f * 2.1 + n * 1.7) * (bump(f, 8, 17) + bump(f, 44, 20)))
            up.append(float(keys([0, 6, 11, 24, 31, 40, 45, 60, 72, 87], [0, -.16, -.12, -.24, .05, .10, -.30, -.22, -.05, 0], t)[0]))
            twist.append(math.copysign(1, math.sin(n * 2.4 + 1)) * float(keys([0, 11, 24, 36, 45, 60, 87], [0, 9, 14, -8, 16, 10, 0], t)[0]))
            skin.append(.30 * up[-1])
        grip.append(pose(up, lean, twist, skin))
    s = joined(old, prick + grip, [(0, rig.Strip(old.rest, old.dir, stab))])
    return s


# ------------------------------------------------------------------------------------------------ tusk
KNOCKS = (0.0, .98, 1.78)                                                                # seconds after the lead: pd_danger.py, KNOCKS


def tusk():
    old = load(np.load(SOURCE + "Work/Tusk_strip.npz"))

    def pose(up, lean, twist, skin, bend=0.0):
        q = rig.Pose()
        q.p[0], q.r[0] = v3(0, 0, up), rig.rot_z(math.radians(twist)) @ rig.rot_y(math.radians(lean)) @ rig.rot_x(math.radians(bend))
        q.p[1], q.r[1] = v3(0, 0, skin), rig.rot_z(math.radians(twist * .25)) @ rig.rot_y(math.radians(lean * .25))
        q.p[2:], q.r[2:] = q.p[1], q.r[1]
        return q

    poses = []
    # the tip stands at 4.0 m: -4.9 is out of sight, -2.6 shows 1.4 m
    a, b, c = (k * 30 for k in KNOCKS)
    x = [0, a + 2.5, a + 6, a + 16, b, b + 2.5, b + 6, b + 14, c, c + 2.5, c + 6, c + 9, c + 17, 75]
    up = [-4.9, -3.15, -3.4, -4.0, -3.9, -2.75, -3.05, -3.6, -3.5, -2.35, -2.7, -2.6, -4.75, -4.9]
    lean = [-15, -9, -11, -15, -15, -6, -9, -14, -15, -2, -6, -4, -14, -15]
    turn = [-22, -14, -16, -26, -28, -12, -14, -28, -30, -8, -10, -8, -20, -22]
    for f in range(76):
        poses.append(pose(*(float(keys(x, k, f)[0]) for k in (up, lean, turn)), -1.2))
    # ---- Grind: 5 s under the hull. It sinks to take hold, heaves with a judder, slips; no two heaves alike
    x = [0, 14, 30, 36, 47, 62, 84, 92, 101, 112, 128, 138, 150]
    up = [0, -.38, .34, .22, -.20, -.52, .46, .30, -.10, -.34, .30, .08, 0]
    lean = [0, -6, 7, 5, -3, -8, 10, 6, 0, -5, 6, 2, 0]
    turn = [0, -9, 8, 5, 12, 15, -12, -9, -3, 9, -6, -2, 0]
    side = [0, 3, -3, -2, 4, 5, -5, -3, 0, -3, 3, 1, 0]
    for f in range(151):
        strain = bump(f, 14, 22) + 1.3 * bump(f, 62, 30) + .8 * bump(f, 112, 24)
        judder = strain * math.sin(f * 1.9)
        u, l, t, s = (float(keys(x, k, f)[0]) for k in (up, lean, turn, side))
        poses.append(pose(u + .035 * judder, l + .9 * judder, t + 1.4 * strain * math.sin(f * 1.3 + 1), .35 * max(u, 0) + .10 * min(u, 0), s))
    return joined(old, poses)


# ------------------------------------------------------------------------------------------------ the two that stand
def arm_pose(a, rest_f, theta, psi, rho, swell, foot, breath, stretch=1.0):
    p, fr = a.solve(theta, psi, rho, 1.0, stretch)
    cp, cf = a.sample(p, fr)
    q = rig.Pose()
    n = a.columns
    q.p[:n], q.r[:n], q.scale[:n] = cp, rig.frames_relative(cf, rest_f), np.interp(np.linspace(0, 1, n), a.s, np.broadcast_to(swell, a.s.shape))
    q.p[n:foot], q.scale[n:foot] = 0, breath
    return q, cp, rig.frames_relative(cf, rest_f)


def scythe():
    a, old = clips.SCYTHE, clips.scythe()[0]
    s = a.s
    rest = rig.over(clips.S_REST, a.stops, s)
    rest_f = a.sample(*a.solve(rest))[1]

    def pose(th, ps, ro, sw, breath):
        q, _, _ = arm_pose(a, rest_f, th, ps, ro, sw, rig.COLUMNS, breath)
        return q

    stops = lambda values: rig.over(values, a.stops, s)
    # ---- Recover: the blade runs out, whips up past its place, hangs over to the other side and settles
    track = clips.Track(a, [
        (215.5, dict(theta=[16, 42, 66, 86, 99, 103, 102, 100], psi=[-46, -56, -60, -60, -60, -60, -60, -60], rho=[0, 0, 0, 0, -45, -88, -90, -90], swell=1.0)),
        (219.5, dict(theta=[8, 24, 44, 68, 92, 106, 112, 114], psi=[-42, -56, -64, -68, -72, -76, -80, -84], rho=[0, 0, 0, 0, -36, -70, -74, -74])),
        (228, dict(theta=[-12, -26, -26, -4, 40, 84, 114, 140], psi=[4, 2, -4, -12, -20, -28, -36, -44], rho=[0, 0, 0, 0, -8, -18, -20, -20])),
        (236, dict(theta=[-4, -13, -10, 12, 60, 106, 137, 162], psi=[5, 9, 11, 12, 13, 14, 15, 16], rho=0)),
        (242, dict(theta=[-7, -20, -20, -1, 46, 91, 120, 145], psi=[-1, -2, -3, -3, -4, -4, -4, -5])),
        (246, dict(theta=clips.S_REST, psi=0, rho=0))], lag=1.6)
    recover = []
    first = 217
    for f in range(first, 247):
        th, ps, ro, sw = (track.at(k, f) for k in ("theta", "psi", "rho", "swell"))
        w = float(smooth(241, 246, f))                                                   # frame 246 is exactly the rest: the lag of the far end runs out
        recover.append(pose(th * (1 - w) + rest * w, ps * (1 - w), ro * (1 - w), sw * (1 - w) + w, 1.0))
    part = rig.Strip(old.rest, old.dir, recover)
    # ---- Idle: 8 s. Weighs its blade, feels low to the left, freezes, rears and looks right, a snap of the blade, settles
    idle = []
    for f in range(IDLE + 1):
        def at(shift=9.0):                                                               # the wave runs from the foot to the tip
            return np.clip(f - shift * s * bump(f, 0, IDLE), 0, IDLE)
        t = at()
        curve = lambda x, y: rig.pchip(x, np.repeat(np.asarray(y, float)[:, None], len(s), 1), t)
        low = curve([0, 40, 66, 84, 110, 240], [0, .75, 1, .92, 0, 0])
        high = curve([0, 104, 138, 166, 196, 240], [0, 0, 1, .85, 0, 0])
        side = curve([0, 22, 62, 88, 126, 150, 170, 205, 240], [0, -4, 24, 18, -14, -26, -20, 5, 0])
        th = rest + low * stops([4, 12, 18, 16, 12, 10, 8, 4]) + high * stops([-5, -12, -16, -14, -2, 12, 4, -14])
        ps = side * smooth(0, .85, s)
        ro = side * .5 * smooth(.35, 1, s)
        th = th + 12 * bump(f, 152, 9) * smooth(.45, 1, s) - 7 * bump(f, 159, 12) * smooth(.45, 1, s)                      # a snap
        ps = ps + 1.6 * np.sin(f * 1.7 - 7 * s) * s * (bump(f, 60, 26) + bump(f, 196, 24))                                  # shivers
        th = th + 1.5 * np.sin(2 * math.pi * f / 80 - 2.5 * s) * smooth(0, .4, s) * smooth(0, 14, f) * (1 - smooth(IDLE - 14, IDLE, f))
        idle.append(pose(th, ps, ro, 1 + .05 * np.sin(2 * math.pi * f / 60 - 8 * s) * (1 - s) * smooth(0, 14, f) * (1 - smooth(IDLE - 14, IDLE, f)), 1 + .02 * math.sin(math.pi * f / 60) ** 2))
    # ---- Hurt: curled back over its foot, the blade thrown up
    hurt = pose(rest + stops([-10, -24, -34, -30, -14, 6, 22, 30]), 10 * s, 0.0, 1 + .10 * (1 - s), .94)
    return joined(old, idle + [hurt], [(first, part)])


def quill():
    a, old = clips.QUILL, clips.quill()[0]
    s, n = a.s, a.columns
    rest = rig.over(clips.Q_REST, a.stops, s)
    rest_f = a.sample(*a.solve(rest))[1]
    groups = [np.linspace(0, n - 1, g[1] - g[0] + 1) for g in (clips.QUILL_FRONT, clips.QUILL_BACK)]

    def pose(th, ps, sw, swing, front, back, breath=1.0, stretch=1.0):
        q, cp, relative = arm_pose(a, rest_f, th, ps, 0.0, sw, 24, breath, stretch)
        for g, (lo, hi), length in zip(groups, (clips.QUILL_FRONT, clips.QUILL_BACK), (front, back)):
            i = np.minimum(g.astype(int), n - 2)
            u = (g - i)[:, None]
            q.p[lo:hi + 1] = cp[i] * (1 - u) + cp[i + 1] * u
            q.r[lo:hi + 1] = relative[np.round(g).astype(int)]
            q.swing[lo:hi + 1] = np.radians(np.interp(g / (n - 1), s, np.broadcast_to(swing, s.shape)))
            q.scale[lo:hi + 1] = np.interp(g / (n - 1), s, np.broadcast_to(length, s.shape))
        return q

    stops = lambda values: rig.over(values, a.stops, s)
    # ---- Contract: as before, and the whole mast shakes with the rattle, harder and harder, until that stops 0.15 s before the throw
    old_track = clips.quill_track()
    draw = []
    for f in range(169, 204):
        th, ps, sw, swing, front, back = (old_track.at(k, f) for k in ("theta", "psi", "swell", "swing", "front", "back"))
        shake = float(smooth(172, 196, f) * (1 - smooth(198.2, 199.8, f)))
        beat = math.sin(f * 2.45)
        ps = ps + 7.5 * shake * beat * smooth(.1, 1, s)
        th = th + 3.0 * shake * math.sin(f * 2.45 + 1.3) * smooth(.2, 1, s)
        swing = swing + 13 * shake * np.sin(f * 2.45 + 5 * s)
        draw.append(pose(th, ps, sw, swing, front, back, 1.0, old_track.at("stretch", f)))
    # ---- Throw up to 208 as before; then the recoil kicks the mast back, it nods and the new bristles push out
    track = clips.Track(a, [
        (205.5, dict(theta=[4, 8, 16, 26, 34], swing=18, front=1.0, back=1.0, swell=1.0, stretch=1.06)),
        (207, dict(theta=[8, 24, 42, 58, 70], swing=22, front=.24, back=.9, swell=[1, .94, .9, .9, .95], stretch=1.1)),
        (209, dict(theta=[9, 27, 46, 64, 78], swing=12, front=.24, back=.85, stretch=1.05)),
        (214.5, dict(theta=[-24, -50, -48, -28, -14], swing=-24, front=.24, back=.88, swell=[1.08, 1.12, 1.08, 1.0, 1.0], stretch=.92)),
        (221, dict(theta=[0, -4, 12, 40, 62], swing=14, front=.28, swell=1.0, stretch=1.02)),
        (228, dict(theta=[-16, -38, -26, 2, 22], swing=-8, front=.55, back=.95, stretch=1.0)),
        (235, dict(theta=[-10, -26, -12, 18, 41], swing=4, front=.85)),
        (243, dict(theta=clips.Q_REST, swing=0, front=1.0, back=1.0)), (246, dict(theta=clips.Q_REST, swing=0))], lag=1.2)
    recover = []
    for f in range(209, 247):
        th, sw, swing, front, back = (track.at(k, f) for k in ("theta", "swell", "swing", "front", "back"))
        recover.append(pose(th, 0.0, sw, swing, front, back, 1.0, track.at("stretch", f)))
    # ---- Idle: 8 s. Breathes, the bristles rise in waves, it bends forward and listens, a rattle, looks away, settles
    idle = []
    for f in range(IDLE + 1):
        t = np.clip(f - 7.0 * s * bump(f, 0, IDLE), 0, IDLE)
        ends = float(smooth(0, 14, f) * (1 - smooth(IDLE - 14, IDLE, f)))
        curve = lambda x, y: rig.pchip(x, np.repeat(np.asarray(y, float)[:, None], len(s), 1), t)
        bow = curve([0, 44, 72, 96, 126, 240], [0, .8, 1, .9, 0, 0])
        tall = curve([0, 118, 150, 176, 212, 240], [0, 0, 1, .8, 0, 0])
        side = curve([0, 60, 90, 140, 172, 210, 240], [0, 20, 12, -24, -18, 6, 0])
        rattle = bump(f, 72, 22) + .8 * bump(f, 150, 20)
        th = rest + bow * stops([5, 14, 20, 20, 16]) + tall * stops([4, 9, 4, -12, -20]) + 1.8 * ends * np.sin(2 * math.pi * f / 80 - 2 * s) * s
        ps = side * smooth(0, .9, s) + 2.2 * rattle * math.sin(f * 2.3) * s
        swing = 9 * ends * np.sin(2 * math.pi * f / 80 - 5 * s) - 14 * tall + 10 * bow + 9 * rattle * np.sin(f * 2.3 + 6 * s)
        idle.append(pose(th, ps, 1 + .06 * ends * np.sin(2 * math.pi * f / 60 - 6 * s), swing, 1.0, 1.0, 1 + .02 * math.sin(math.pi * f / 60) ** 2))
    hurt = pose(rest + stops([-12, -28, -34, -22, -8]), 9 * s, 1 + .12 * (1 - s), -26.0, 1.0, 1.0, .94, .94)
    return joined(old, idle + [hurt], [(169, rig.Strip(old.rest, old.dir, draw)), (209, rig.Strip(old.rest, old.dir, recover))])


def load(z):
    s = rig.Strip.__new__(rig.Strip)
    s.rest, s.dir, s.p, s.w, s.swing, s.scale = (z[k] for k in ("rest", "dir", "p", "w", "swing", "scale"))
    s.frames = len(s.p)
    return s


def same(s, a, b, what, most=.03):
    """Two frames that the game treats as one moment."""
    d = max(np.abs(s.p[a] - s.p[b]).max(), np.abs(s.w[a] - s.w[b]).max() * .5)
    print("JOINT %-34s %3d = %3d   %.3f%s" % (what, a, b, d, "" if d < most else "   <-- JUMP"))
    return d < most


def main():
    os.makedirs(OUT, exist_ok=True)
    good, boxes = True, {}
    for name, make in (("Lancet_A", lambda: lancet("A")), ("Lancet_B", lambda: lancet("B")), ("Lancet_C", lambda: lancet("C")), ("Tusk", tusk), ("Scythe", scythe), ("Quill", quill)):
        s = make()
        if name.startswith("Lancet"):
            joints = [(82, 0, "prick -> stab"), (9, 83, "stab -> grip"), (170, 39, "grip -> retract")]
        elif name == "Tusk":
            joints = [(157, 0, "knock -> break"), (15, 158, "break -> grind"), (308, 45, "grind -> sink"), (82, 157, "knock starts below")]
        else:
            joints = [(322, 168, "idle = draw"), (562, 322, "idle loop"), (246, 322, "recover -> idle"), (48, 322, "emerge -> idle")]
        good &= all([same(s, a, b, name + " " + what) for a, b, what in joints])
        s.write(OUT + "T_PD_%s_Pose.exr" % name)
        np.savez_compressed(OUT + name + "_strip.npz", rest=s.rest, dir=s.dir, p=s.p, w=s.w, swing=s.swing, scale=s.scale)
        z = np.load(OUT + "../mesh/%s.npz" % name)
        lo, hi = np.full(3, 1e9), np.full(3, -1e9)
        for f in range(s.frames):
            q = s.move(z["p"].astype(float), z["c"].astype(float), f) * 100
            q = q[q[:, 2] > -5]                                                          # what waits under the street needs no box
            if len(q):
                lo, hi = np.minimum(lo, q.min(0)), np.maximum(hi, q.max(0))
        o = json.load(open(SOURCE + "Work/SM_PD_%s.json" % name))
        rest = z["p"].astype(float) * 100
        rlo, rhi = rest.min(0), rest.max(0)
        lo, hi = np.minimum(lo, o["pose_min_cm"]), np.maximum(hi, o["pose_max_cm"])
        up, down = np.maximum(hi - rhi, 0) + 12, np.maximum(rlo - lo, 0) + 12
        up[1], down[1] = down[1], up[1]                                                  # Unreal's Y is Blender's -Y
        down[2] = min(down[2], 60)
        boxes[name] = dict(frames=s.frames, up=up.round(1).tolist(), down=down.round(1).tolist())
        print("BOX %-9s frames %d, wider than on 26 Dec by %s and %s cm" % (name, s.frames, (np.array(o["pose_min_cm"]) - lo).round().tolist(), (hi - o["pose_max_cm"]).round().tolist()))
    json.dump(boxes, open(OUT + "boxes.json", "w"), indent=1)
    print("MOVES", "good" if good else "BAD")


if __name__ == "__main__":
    main()
