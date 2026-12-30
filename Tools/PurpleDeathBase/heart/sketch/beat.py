"""Heartbeat for sculpted sketches. A beat is a sum of modes: a movement per vertex, a delay per vertex and a curve in time."""
import glob, os, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import lib
from lib import *

FRAMES = 32                                              # one beat; 24 pictures a second = 45 beats a minute
MODES, ANCHORS, RIGID = [], [], []
SS = L.smoothstep


def key(t, keys):
    """Periodic curve through (time, value) keys, eased between them."""
    k = sorted(keys)
    k = [(k[-1][0] - 1, k[-1][1])] + k + [(k[0][0] + 1, k[0][1])]
    x, y = np.array(k).T
    t = np.mod(t, 1.0)
    i = np.clip(np.searchsorted(x, t, side="right") - 1, 0, len(x) - 2)
    f = (t - x[i]) / (x[i + 1] - x[i])
    f = f * f * (3 - 2 * f)
    return y[i] + (y[i + 1] - y[i]) * f


FORE = [(0.90, 0.0), (0.02, 1.0), (0.12, 0.85), (0.27, -0.35), (0.42, -0.30), (0.66, 0.0)]     # forechambers clench first ("lub")
MAIN = [(0.08, -0.15), (0.20, 1.0), (0.35, 0.95), (0.52, -0.22), (0.66, -0.30), (0.90, -0.10)]     # main chambers clench hard ("DUB"), spring back
WAVE = [(0.0, 0.0), (0.07, 1.0), (0.15, 0.5), (0.20, 0.62), (0.36, 0.0), (0.99, 0.0)]     # bulge that runs down a vessel


def near(P_, path, radii):
    path, radii = np.asarray(path, float), np.asarray(radii, float)
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
    best = np.full(len(P_), 1e9); q = np.zeros((len(P_), 3)); r = np.zeros(len(P_)); al = np.zeros(len(P_)); ax = np.zeros((len(P_), 3))
    for i in range(len(path) - 1):
        a, d = path[i], path[i + 1] - path[i]
        n = max(d @ d, 1e-9)
        t = np.clip((P_ - a) @ d / n, 0, 1)
        c = a + t[:, None] * d
        rr = radii[i] + (radii[i + 1] - radii[i]) * t
        e = np.linalg.norm(P_ - c, axis=1) / np.maximum(rr, 0.05)
        m = e < best
        best[m], q[m], r[m], al[m], ax[m] = e[m], c[m], rr[m], s[i] + t[m] * math.sqrt(n), d / math.sqrt(n)
    return best, q, r, al, ax, s[-1]


def chamber(path, radii, curve_=MAIN, squeeze=0.22, shorten=0.0, twist=0.0, delay=0.0, reach=1.6, speed=None, low=(0.0, 1.0), full=1.12):
    """Squeezes towards its axis, shortens towards its first point and wrings."""
    def make(P_):
        e, q, r, al, ax, total = near(P_, path, radii)
        w = (SS(max(reach, full + 0.15), full, e) * SS(low[0], low[1], P_[:, 2]))[:, None]
        v = w * (-squeeze * (P_ - q) - shorten * (q - np.asarray(path[0], float)) + twist * (al / total)[:, None] * np.cross(ax, P_ - q))
        return v, w[:, 0], -1.0, delay + (al / speed if speed else 0 * al)
    MODES.append((make, curve_))


def vessel(path, radii, amp=0.35, delay=0.2, speed=30.0, reach=1.8, fade=0.35, curve_=WAVE):
    """A bulge that runs from the first point to the last. speed = metres per beat."""
    def make(P_):
        e, q, r, al, ax, total = near(P_, path, radii)
        w = (SS(reach, 1.1, e) * (1 - fade * al / total) * SS(-0.5, 0.2, P_[:, 2]))[:, None]
        return w * amp * (P_ - q), w[:, 0], 1.0, delay + al / speed
    MODES.append((make, curve_))


def ground_wave(amp=0.32, start=5.0, delay=0.32, speed=17.0):
    def make(P_):
        r = np.hypot(P_[:, 0], P_[:, 1])
        w = SS(start - 1.5, start + 1.0, r) * SS(1.0, 0.3, P_[:, 2]) * SS(10.6, 9.2, r)
        v = np.zeros_like(P_); v[:, 2] = w * amp
        return v, w * 0.8, 1.0, delay + np.maximum(r - start, 0) / speed
    MODES.append((make, WAVE))


def anchor(at, r):
    """Everything within r moves as one piece (egg with its cup)."""
    ANCHORS.append((np.asarray(at, float), r))


def field(P_):
    P_ = np.asarray(P_, float)
    out = []
    for make, c in MODES:
        v, g, sign, ph = make(P_)
        for at, r in ANCHORS:
            w = SS(r * 1.75, r * 1.15, np.linalg.norm(P_ - at, axis=1))
            if w.max() > 0:
                va, _, _, pa = make(at[None])
                v = v * (1 - w[:, None]) + va * w[:, None]
                ph = ph * (1 - w) + pa[0] * w
                g = g * (1 - w)
        out.append((v.astype(np.float32), g.astype(np.float32), sign, ph.astype(np.float32), c))
    return out


def pose(f, t):
    d, blood = 0.0, 0.0
    for v, g, sign, ph, c in f:
        x = key(t - ph, c).astype(np.float32)
        d = d + v * x[:, None]
        blood = blood + g * (np.clip(x, 0, 1) if sign > 0 else 0.45 * np.clip(0.4 - x, 0, 0.7) / 0.7)
    return d, np.clip(blood, 0, 1)


def living(m, red=(0.085, 0.0045, 0.010), most=0.72):
    """Skin pattern sticks to the flesh while it moves; blood shows through where it swells."""
    t = m.node_tree
    a = t.nodes.new("ShaderNodeAttribute"); a.attribute_name = "rest"
    for l in list(t.links):
        if l.from_node.type == "NEW_GEOMETRY" and l.from_socket.name == "Position":
            to = l.to_socket; t.links.remove(l); t.links.new(a.outputs["Vector"], to)
    s = t.nodes["Principled BSDF"]
    base = s.inputs["Base Color"].links[0].from_socket
    b = t.nodes.new("ShaderNodeAttribute"); b.attribute_name = "blood"
    r = t.nodes.new("ShaderNodeMapRange"); r.inputs[4].default_value = most
    t.links.new(b.outputs["Fac"], r.inputs[0])
    x = t.nodes.new("ShaderNodeMix"); x.data_type = "RGBA"
    t.links.new(r.outputs[0], x.inputs[0]); t.links.new(base, x.inputs[6]); x.inputs[7].default_value = (*red, 1)
    t.links.new(x.outputs[2], s.inputs["Base Color"])
    return m


_state = {}


def prepare():
    bodies = [o for o in bpy.data.objects if o.name in ("Body", "Growth")]
    for o in bodies:
        p = L.coords(o).copy()
        a = o.data.attributes.new("rest", "FLOAT_VECTOR", "POINT"); a.data.foreach_set("vector", p.astype(np.float32).ravel())
        o.data.attributes.new("blood", "FLOAT", "POINT")
        _state[o.name] = (o, p, field(p))
        print("VERTS", o.name, len(p), flush=True)
    living(bpy.data.materials["Cover"], (0.042, 0.004, 0.009), 0.8)
    for o, at in RIGID:
        _state[o.name] = (o, None, field(np.asarray(at, float)[None]), o.location.copy())


def set_time(t):
    for st in _state.values():
        o, p, f = st[:3]
        d, blood = pose(f, t)
        if p is None:
            o.location = st[3] + Vector(d[0]); continue
        L.set_coords(o, (p + d).astype(np.float32))
        o.data.attributes["blood"].data.foreach_set("value", blood)
        o.data.update()


def shoot_beat(folder, letter, build, size, height, times, samples=(960, 600, 14), yaw=-122):
    """Uses lib.shoot for scene and cameras, but every picture becomes a row of pictures."""
    MODES.clear(); ANCHORS.clear(); RIGID.clear(); _state.clear()
    out = os.path.join(folder, "frames", letter)
    os.makedirs(out, exist_ok=True)
    w, h, n = samples

    def render(path, w0, h0, _):
        sc = bpy.context.scene
        kind = "main" if w0 > 1000 else "inset"
        if not _state:
            prepare()
        sc.render.use_persistent_data = True
        sc.render.resolution_x, sc.render.resolution_y = (w, h) if kind == "main" else (int(w * 0.375), int(w * 0.28))
        sc.cycles.samples = n
        for i in times:
            set_time(i / FRAMES)
            sc.render.filepath = os.path.join(out, "%s_%02d.png" % (kind, i))
            bpy.ops.render.render(write_still=True)
        shutil.copy(sc.render.filepath, path)
    old, kit._render = kit._render, render
    try:
        lib.shoot(os.path.join(out, "_tmp.png"), build, size, height, seed=ord(letter), yaw=yaw)
    finally:
        kit._render = old
    os.remove(os.path.join(out, "_tmp.png"))
