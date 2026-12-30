"""Shared parts for the Heart and Nest sketches: painted flesh, patterned cyst eggs, sockets, arteries, framing."""
import math, os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils import Vector
import kit
from kit import L, plain, solid

rad = math.radians


def P(ang, r, z=0.0, c=(0, 0)):
    return (c[0] + r * math.cos(rad(ang)), c[1] + r * math.sin(rad(ang)), z)


def unit(v):
    v = np.asarray(v, float)
    return v / max(np.linalg.norm(v), 1e-9)


def basis(n):
    n = unit(n)
    a = np.cross(n, (0, 0, 1)) if abs(n[2]) < 0.95 else np.cross(n, (0, 1, 0))
    a = unit(a)
    return a, unit(np.cross(n, a)), n


def fib(n):
    i = np.arange(n) + 0.5
    z = 1 - 2 * i / n
    t = math.pi * (1 + 5 ** 0.5) * i
    r = np.sqrt(1 - z * z)
    return np.stack([r * np.cos(t), r * np.sin(t), z], 1)


def curve(points, n=24, values=None):
    """Catmull-Rom through points; returns points (and values) resampled."""
    p = np.asarray(points, float)
    v = np.asarray(values, float)[:, None] if values is not None else np.zeros((len(p), 1))
    q = np.concatenate([p, v], 1)
    q = np.concatenate([[2 * q[0] - q[1]], q, [2 * q[-1] - q[-2]]])
    out = []
    for t in np.linspace(0, len(p) - 1 - 1e-6, n):
        i = int(t); f = t - i
        a, b, c, d = q[i:i + 4]
        out.append(0.5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f * f + (3 * b - a - 3 * c + d) * f ** 3))
    out = np.array(out)
    return (out[:, :3], np.maximum(out[:, 3], 0.01)) if values is not None else out[:, :3]


class B(L.Body):
    def __init__(self, half, top, voxel, seed=1):
        super().__init__((-half, -half, -0.5), (half, half, top), voxel, seed)
        self.horn = np.zeros(self.shape, np.float32)      # pale horn
        self.soft = np.zeros(self.shape, np.float32)      # lighter raw flesh (lips, sockets)
        self.dark = np.zeros(self.shape, np.float32)      # throats

    def tint(self, ch, points, r, amount=1.0):
        f = getattr(self, ch)
        pts = [np.asarray(p, float) for p in points]
        if len(pts) == 1:
            pts = pts * 2
        rs = r if hasattr(r, "__len__") else [r] * len(pts)
        for a, b, ra, rb in zip(pts[:-1], pts[1:], rs[:-1], rs[1:]):
            m = max(ra, rb) * 1.3
            s, g = self._box(np.minimum(a, b) - m, np.maximum(a, b) + m)
            if s is not None:
                d, rr = self._capsule(g, a, b, ra, rb)
                f[s] = np.maximum(f[s], amount * L.smoothstep(1.25, 0.95, d / rr))

    def run(self, points, radii, k=0.3, n=26, ch=None, amount=1.0, **kw):
        p, r = curve(points, n, radii)
        self.tube(p, r, k, **kw)
        if ch:
            self.tint(ch, p, r * 1.12, amount)
        return p, r

    def ring(self, c, up, R, r, k=0.2, wob=0.0, lobes=7, n=48, ch=None, amount=1.0, arc=(0, 360), **kw):
        a, b, u = basis(up)
        pts = []
        for i in range(n + 1):
            t = rad(arc[0] + (arc[1] - arc[0]) * i / n)
            rr = R * (1 + wob * math.sin(lobes * t + 0.7))
            pts.append(np.asarray(c, float) + (a * math.cos(t) + b * math.sin(t)) * rr)
        rs = [r * (1 + 1.5 * wob * math.sin(lobes * 1.0 * rad(arc[0] + (arc[1] - arc[0]) * i / n))) for i in range(n + 1)]
        self.tube(pts, rs, k, **kw)
        if ch:
            self.tint(ch, pts, [x * 1.15 for x in rs], amount)

    def poly(self, c, inr, normals, k=0.2):
        c = np.asarray(c, float)
        m = inr * 1.45 + k
        s, g = self._box(c - m, c + m)
        d = None
        for n in normals:
            v = (g[0] - c[0]) * n[0] + (g[1] - c[1]) * n[1] + (g[2] - c[2]) * n[2] - inr
            d = v if d is None else np.maximum(d, v)
        self._put(s, d.astype(np.float32), k, False)

    def socket(self, at, up, r, claws=5, mound=True, k=None, open_=1.0, turn=0.0):
        """Cup of raw flesh that holds an egg of radius r, with blunt fingers over its shoulder."""
        at, u = np.asarray(at, float), unit(up)
        a, b, _ = basis(u)
        k = k or r * 0.5
        if mound:
            self.ellipsoid(at - u * r * 0.55, (r * 1.2,) * 3, k)
        self.ellipsoid(at, (r * 1.03,) * 3, r * 0.12, carve=True)
        self.capsule(at, at + u * r * 1.5, r * 1.05, r * 1.35, r * 0.12, carve=True)
        self.ring(at + u * r * 0.02, u, r * 1.2, r * 0.2, r * 0.2, ch="soft", amount=0.9)
        if open_ <= 1:
            self.tint("dark", [at - u * r * 0.3], r * 1.08, 0.8)
        else:                                            # empty: slack raw folds that run down to a bare navel
            self.tint("soft", [at - u * r * 0.3], r * 1.15, 0.7)
            for i in range(9):
                t = rad(40 * i)
                e = a * math.cos(t) + b * math.sin(t)
                self.run([at + e * r * 1.05, at + e * r * 0.86 - u * r * 0.55, at + e * r * 0.3 - u * r * 0.98],
                         [r * 0.13, r * 0.15, r * 0.08], r * 0.14, 9)
            self.tint("dark", [at - u * r * 1.0], r * 0.42, 0.75)
        for i in range(claws):
            t = rad(turn + 360 * i / claws)
            d = a * math.cos(t) + b * math.sin(t)
            tip = 0.94 if open_ <= 1 else 1.35
            self.run([at + d * r * 1.3 - u * r * 0.45, at + d * r * 1.3 + u * r * 0.15, at + d * r * tip * 1.12 + u * r * 0.62],
                     [r * 0.2, r * 0.17, r * 0.05], r * 0.12, 8)
            self.tint("horn", [at + d * r * (1.2 if open_ <= 1 else 1.42) + u * r * 0.48, at + d * r * tip * 1.12 + u * r * 0.66], r * 0.13)

    def artery(self, ang, r0, r1, z0, w, bend=12, fork=True, k=0.7, seed=0):
        """Vessel from the body, half sunk in the growth like a root; it forks twice and melts into the ground."""
        g = np.random.default_rng(int(ang * 7) + 5000 + seed)
        s = 1 if g.random() < 0.5 else -1
        m = (r0 + r1) / 2
        p, r = self.run([P(ang, r0, z0), P(ang + s * bend * 0.3, r0 + (m - r0) * 0.5, z0 * 0.3 + w * 0.1),
                         P(ang + s * bend, m, 0.0), P(ang + s * bend * 0.3, r1 * 0.9, -w * 0.12), P(ang - s * bend * 0.4, r1, -w * 0.45)],
                        [w * 1.3, w, w * 0.78, w * 0.5, w * 0.25], k, 24)
        if fork:
            for side, at in ((-1, 7), (1, 10), (-1, 14)):
                q = p[at]
                a0, rr = math.degrees(math.atan2(q[1], q[0])), math.hypot(q[0], q[1])
                self.run([q, P(a0 + side * 9, rr + (r1 - rr) * 0.45, -w * 0.05), P(a0 + side * 15, r1 * 0.97, -w * 0.3)],
                         [w * 0.6, w * 0.4, w * 0.15], k * 0.5, 12)

    def ramp(self, a, b, w0, w1, h):
        """One broad tongue from a throat to the ground: a flat slab with shallow cross folds that melts into the growth."""
        a, b = np.asarray(a, float), np.asarray(b, float)
        side = unit(np.cross(b - a, (0, 0, 1)))
        for f in np.linspace(-1, 1, 7):
            p1, p2 = a + side * f * w0, b + side * f * w1 * 0.9 - (0, 0, h * 0.6) - unit(b - a) * 0.5 * f * f
            self.run([p1, (p1 + p2) / 2 - (0, 0, abs(a[2] - b[2]) * 0.10), p2], [h, h * 0.8, h * 0.45], h * 2.0, 12, ch="soft", amount=0.5)
        for f in np.linspace(0.3, 0.9, 5):
            c = a + (b - a) * f
            w = w0 + (w1 - w0) * f
            z = np.array((0, 0, h * (0.75 - 0.75 * f) - abs(a[2] - b[2]) * 0.10 * math.sin(f * math.pi)))
            self.run([c + side * w * 1.05 + z - (0, 0, h * 0.4), c + unit(b - a) * w * 0.25 + z, c - side * w * 1.05 + z - (0, 0, h * 0.4)],
                     [h * 0.2, h * 0.32, h * 0.2], h * 0.35, 10, ch="soft", amount=0.9)

    def basin(self, at, r, lip=None, depth=0.9, ribs=9, up=(0, 0, 1), k=0.6):
        """Delivery bowl that is open to the sky: thick lip, dark gut, blunt horn ribs inside. No teeth."""
        at, u = np.asarray(at, float), unit(up)
        lip = lip or r * 0.3
        self.ring(at, u, r, lip * 1.25, k, wob=0.03, lobes=5)
        self.ellipsoid(at - u * depth * 0.25, (r * 0.95, r * 0.95, max(depth, lip * 1.2)), lip * 0.3, carve=True)
        self.capsule(at, at + u * r, r * 0.9, r * 1.0, lip * 0.3, carve=True)
        self.ring(at + u * lip * 0.55, u, r * 1.02, lip * 0.62, lip * 0.4, wob=0.03, lobes=5, ch="soft", amount=0.9)
        self.tint("dark", [at - u * depth * 0.6], r * 0.92, 0.9)
        x, y, _ = basis(u)
        for i in range(ribs):
            t = 2 * math.pi * i / ribs
            e = x * math.cos(t) + y * math.sin(t)
            self.run([at + e * r * 1.05 + u * lip * 1.05, at + e * r * 0.8 + u * lip * 0.5, at + e * r * 0.62 - u * depth * 0.35],
                     [lip * 0.3, lip * 0.34, lip * 0.14], lip * 0.2, 8, ch="horn")

    def mouth(self, at, out, w, h, depth, teeth=7, lip=None, tongue=0.0):
        """Delivery mouth: a dark throat that opens along `out`, thick lips, horn ridges, a tongue-ramp to the ground."""
        at, o = np.asarray(at, float), unit(out)
        side = unit(np.cross(o, (0, 0, 1)))
        up = unit(np.cross(side, o))
        lip = lip or min(w, h) * 0.26
        for f in np.linspace(-0.55, 0.55, 5):
            c = at + side * w * f
            hh = h * math.sqrt(max(1 - (f * 1.25) ** 2, 0.1))
            self.capsule(c + o * depth * 0.6, c - o * depth, hh, hh * 0.6, 0.15, carve=True)
            self.tint("dark", [c - o * lip * 0.6, c - o * depth * 1.1], [hh * 0.98, hh], 1.0)
        pts, a = [], np.linspace(0, 2 * math.pi, 41)
        for t in a:
            pts.append(at + side * math.cos(t) * w * 1.05 + up * math.sin(t) * h * 1.08)
        self.tube(pts, [lip * (0.85 + 0.2 * math.sin(3 * t)) for t in a], lip * 0.5)
        self.tint("soft", pts, lip * 1.15, 1.0)
        for i in range(teeth):
            t = math.pi * (0.1 + 0.8 * i / max(teeth - 1, 1))
            b0 = at + side * math.cos(t) * w * 1.02 + up * math.sin(t) * h * 1.05 + o * lip * 0.7
            b1 = at + side * math.cos(t) * w * 0.68 + up * math.sin(t) * h * 0.55 + o * lip * 1.2
            self.run([b0, (b0 + b1) / 2 + o * lip * 0.5, b1], [lip * 0.42, lip * 0.3, lip * 0.06], lip * 0.15, 8, ch="horn")
        if tongue:
            e = at + o * tongue
            for f in (-0.5, 0, 0.5):
                self.run([at - o * depth * 0.5 + side * w * f * 0.8 - up * h * 0.75, at + side * w * f - up * h * 0.8 + o * lip,
                          (e[0] + side[0] * w * f * 1.7, e[1] + side[1] * w * f * 1.7, 0.02)],
                         [h * 0.2, h * 0.24, h * 0.12], h * 0.3, 12, ch="soft", amount=0.75)

    def finish(self, mat, name="Body"):
        self.flush_vessels()
        p, q = self.mesh()
        o = L.new_object(name, p, q)
        for ch in ("vess", "horn", "soft", "dark"):
            at = o.data.attributes.new(ch, "FLOAT", "POINT")
            at.data.foreach_set("value", self.sample(getattr(self, ch), p).astype(np.float32))
        o.data.materials.append(mat)
        return o


def hide(scale=1.0, tone=(0.019, 0.0075, 0.021), ridge=(0.043, 0.0115, 0.044), soft=(0.085, 0.020, 0.062), horn=(0.27, 0.205, 0.15),
         rough=0.3, bump=0.45, name="Hide"):
    m = kit.flesh(tone, ridge, rough, bump, scale, name)
    t = m.node_tree
    s = t.nodes["Principled BSDF"]
    base = s.inputs["Base Color"].links[0].from_socket
    geo = t.nodes.new("ShaderNodeNewGeometry")

    def rng(src, lo, hi):
        r = t.nodes.new("ShaderNodeMapRange")
        r.inputs[1].default_value, r.inputs[2].default_value = lo, hi
        t.links.new(src, r.inputs[0])
        return r.outputs[0]

    def mix(a, colour, f):
        x = t.nodes.new("ShaderNodeMix")
        x.data_type = "RGBA"
        t.links.new(a, x.inputs[6])
        x.inputs[7].default_value = (*colour, 1)
        t.links.new(f, x.inputs[0])
        return x.outputs[2]

    def att(n):
        a = t.nodes.new("ShaderNodeAttribute")
        a.attribute_name = n
        return a.outputs["Fac"]
    out = mix(base, tuple(c * 1.25 for c in ridge), rng(geo.outputs["Pointiness"], 0.515, 0.60))
    out = mix(out, ridge, rng(att("vess"), 0.0, 1.4))
    out = mix(out, soft, rng(att("soft"), 0.0, 1.0))
    out = mix(out, horn, rng(att("horn"), 0.25, 0.75))
    out = mix(out, (0.004, 0.0015, 0.003), rng(att("dark"), 0.1, 0.9))
    t.links.new(out, s.inputs["Base Color"])
    return m


# ------------------------------------------------------------------------------------------------ eggs
def _eggmat():
    m = bpy.data.materials.get("EggSkin")
    if m:
        return m
    m = plain((0.2, 0.14, 0.1), 0.3, 0.0, "EggSkin")
    t = m.node_tree
    s = t.nodes["Principled BSDF"]
    a = t.nodes.new("ShaderNodeAttribute")
    a.attribute_name = "rise"
    r = t.nodes.new("ShaderNodeValToRGB")
    e = r.color_ramp.elements
    e[0].position, e[0].color = 0.0, (0.085, 0.006, 0.008, 1)          # dull red deep in the seams
    e[1].position, e[1].color = 1.0, (0.40, 0.30, 0.20, 1)            # pale horn on the ridges
    for pos, c in ((0.22, (0.055, 0.014, 0.035)), (0.45, (0.15, 0.085, 0.085)), (0.75, (0.27, 0.19, 0.14))):
        x = e.new(pos)
        x.color = (*c, 1)
    n = t.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = 2.5
    ad = t.nodes.new("ShaderNodeMath")
    ad.operation = "MULTIPLY_ADD"
    ad.inputs[1].default_value, ad.inputs[2].default_value = 0.25, -0.125
    su = t.nodes.new("ShaderNodeMath")
    t.links.new(n.outputs[0], ad.inputs[0])
    t.links.new(ad.outputs[0], su.inputs[0])
    t.links.new(a.outputs["Fac"], su.inputs[1])
    t.links.new(su.outputs[0], r.inputs[0])
    t.links.new(r.outputs[0], s.inputs["Base Color"])
    return m


def egg(kind, at, r, up=(0, 0, 1), long=1.12, seed=0):
    """Cyst with a raised pattern. kinds: net, studs, ribs, seam, plates, whorl, scales."""
    bpy.ops.mesh.primitive_ico_sphere_add(radius=1, subdivisions=6 if kind != "studs" else 7)
    o = bpy.context.object
    d = L.coords(o)
    d /= np.linalg.norm(d, axis=1)[:, None]
    ss = L.smoothstep
    lon, z = np.arctan2(d[:, 1], d[:, 0]), d[:, 2]

    def near(n):
        c = fib(n)
        dot = np.clip(d @ c.T, -1, 1)
        ang = np.sort(np.arccos(dot), axis=1)
        return ang[:, 0], ang[:, 1], math.sqrt(4 * math.pi / n)
    if kind == "net":                                   # reticulate resting spore: ridges round deep pits
        a, b, w = near(46)
        rise = ss(0.42 * w, 0.0, b - a)
        h = rise * 0.13
        rise = 0.12 + rise * 0.85
    elif kind == "studs":                               # tardigrade egg: pegs that end in little cups
        a, b, w = near(60)
        peg = ss(0.40 * w, 0.27 * w, a)
        cup = ss(0.2 * w, 0.08 * w, a)
        h = peg * 0.24 - cup * 0.10
        rise = 0.30 + peg * 0.65 - cup * 0.6
    elif kind == "ribs":                                # endospore coat: ridges from pole to pole
        c = 0.5 + 0.5 * np.cos(lon * 11 + 0.5 * np.sin(z * 5))
        f = np.sqrt(np.clip(1 - z * z, 0, 1))
        rise = c ** 1.5 * ss(0.15, 0.55, f) + ss(0.28, 0.1, f)
        h = rise * 0.12
        rise = 0.12 + 0.85 * rise
    elif kind == "seam":                                # oocyst: thick wall that splits along a zipper
        s = np.abs(d[:, 0] + 0.10 * np.sign(np.sin(lon * 0 + d[:, 1] * 16)) * ss(1.0, 0.8, np.abs(d[:, 1])) * 0.7)
        gap = ss(0.17, 0.05, s)
        lip = ss(0.36, 0.2, s) * (1 - gap)
        h = lip * 0.10 - gap * 0.16
        rise = 0.62 + lip * 0.4 - gap * 0.75
    elif kind == "tri":                                 # spore with a three-armed scar and a warty coat
        n = [np.array((math.cos(t), math.sin(t))) for t in (0.4, 2.5, 4.6)]
        g_ = np.full(len(d), 9.0)
        for v in n:
            al, ac = d[:, 0] * v[0] + d[:, 1] * v[1], np.abs(-d[:, 0] * v[1] + d[:, 1] * v[0])
            g_ = np.minimum(g_, np.where((al > 0) & (z > -0.3), ac, 9.0))
        gap, lip = ss(0.09, 0.03, g_), ss(0.30, 0.16, g_)
        a, b, w = near(90)
        wart = ss(0.42 * w, 0.15 * w, a) * (1 - lip)
        h = lip * (1 - gap) * 0.13 - gap * 0.1 + wart * 0.06
        rise = 0.36 + lip * 0.55 - gap * 0.9 + wart * 0.35
    elif kind == "plates":                              # armoured cyst: raised plates, red seams
        a, b, w = near(16)
        e = ss(0.03, 0.20, b - a)
        h = e * 0.11
        rise = 0.02 + e * (0.55 + 0.4 * ss(0.75 * w, 0.25 * w, a) * 0 + 0.35 * ss(0.5, 0.2, b - a))
    elif kind == "whorl":                               # spiral bands
        c = 0.5 + 0.5 * np.cos(4 * lon + 11 * z)
        cap = ss(0.80, 0.93, np.abs(z))
        rise = np.maximum(c ** 1.3 * (1 - cap), cap * 0.30)
        h = rise * 0.10
        rise = 0.1 + 0.85 * rise
    else:                                               # scales: overlapping lobes
        a, b, w = near(34)
        h = 0.16 * (1 - ss(0, 0.62 * w, a)) + 0.04
        rise = 0.15 + 0.8 * ss(0.62 * w, 0.2 * w, a)
    co = d * (1 + h - 0.05)[:, None] * np.array([1, 1, long])
    a, b, u = basis(up)
    co = (co[:, :1] * a + co[:, 1:2] * b + co[:, 2:] * u) * r + np.asarray(at, float)
    o.data.vertices.foreach_set("co", co.astype(np.float32).ravel())
    at_ = o.data.attributes.new("rise", "FLOAT", "POINT")
    at_.data.foreach_set("value", rise.astype(np.float32))
    o.data.polygons.foreach_set("use_smooth", np.ones(len(o.data.polygons), bool))
    o.data.update()
    o.data.materials.append(_eggmat())
    return o


def loads(at, n=7, r=0.4, spread=1.0, seed=3, flat=0.45):
    """Ore and scrap that a harvester has just dropped at the mouth."""
    g = np.random.default_rng(seed)
    ore = plain((0.055, 0.10, 0.065), 0.4, 0.3, "Ore")
    metal = plain((0.21, 0.19, 0.17), 0.4, 0.75, "Metal")
    for i in range(n):
        bpy.ops.mesh.primitive_ico_sphere_add(radius=1, subdivisions=1)
        o = bpy.context.object
        s = r * g.uniform(0.6, 1.1)
        o.location = (at[0] + np.clip(g.normal(), -1.4, 1.4) * spread, at[1] + g.normal() * spread * flat, at[2] + s * 0.4)
        o.scale = (s * g.uniform(0.7, 1.3), s * g.uniform(0.7, 1.1), s * g.uniform(0.6, 1.0))
        o.rotation_euler = g.uniform(0, 6, 3)
        o.data.materials.append(ore if i % 2 else metal)


# ------------------------------------------------------------------------------------------------ scene
def growth(radius, unit_, rings=0, seed=2, veins=11):
    """Living growth: a skin with a thick advancing lip and veins that run outwards; rings = swelling waves."""
    nr, na = 90, 420
    g = np.random.default_rng(seed)
    ph = g.uniform(0, 6.28, 8)
    th = np.linspace(0, 2 * math.pi, na, endpoint=False)
    edge = radius * (1 + 0.05 * np.sin(5 * th + ph[0]) + 0.035 * np.sin(9 * th + ph[1]) + 0.03 * np.abs(np.sin(11.5 * th + ph[2])) * 1.0)
    f = np.linspace(0, 1, nr)[:, None]
    R = f * edge[None, :]
    wob = 0.25 * np.sin(6 * f + ph[3]) + 0.12 * np.sin(15 * f + ph[4])
    v = np.abs(np.sin((th[None, :] + wob * f) * veins / 2))
    vein = L.smoothstep(0.30, 0.0, v * (0.35 + f)) * L.smoothstep(1.0, 0.8, f)
    H = unit_ * (0.035 + 0.05 * vein + 0.06 * np.exp(-((f - 0.93) / 0.045) ** 2)) * np.sqrt(np.clip((1 - f) / 0.07, 0, 1))
    for i in range(rings):
        c = 0.52 + 0.40 * i / max(rings, 1)
        H = H + unit_ * 0.07 * np.exp(-((f - c - 0.012 * np.sin(8 * th[None, :] + i)) / 0.02) ** 2)
    x, y = R * np.cos(th), R * np.sin(th)
    pts = np.stack([x, y, np.broadcast_to(H, x.shape) - 0.015], -1).reshape(-1, 3)
    i, j = np.meshgrid(np.arange(nr - 1), np.arange(na), indexing="ij")
    j2 = (j + 1) % na
    q = np.stack([i * na + j, (i + 1) * na + j, (i + 1) * na + j2, i * na + j2], -1).reshape(-1, 4)
    o = L.new_object("Growth", pts, q)
    o.data.materials.append(kit.flesh((0.013, 0.0065, 0.015), (0.030, 0.009, 0.032), 0.6, 0.5, 6.0 / unit_ ** 0.9 * 0.55, "Cover"))


def tank_and_men(x, y, mx, my):
    olive = plain((0.13, 0.13, 0.10), 0.7, 0.2, "TankOlive")
    dark = plain((0.04, 0.038, 0.034), 0.8, name="Track")
    cloth = plain((0.17, 0.15, 0.11), 0.9, name="Cloth")
    solid("box", (x, y, 1.0), (5.9, 2.9, 1.3), olive)
    for s in (-1.35, 1.35):
        solid("box", (x, y + s, 0.45), (6.1, 0.55, 0.9), dark)
    solid("box", (x - 0.2, y, 2.05), (2.6, 2.0, 0.8), olive)
    solid("box", (x - 3.0, y, 2.1), (3.4, 0.16, 0.16), olive)
    for n in range(4):
        px, py = mx + n * 0.95, my + 0.4 * (n % 2)
        solid("cyl", (px, py, 0.75), (0.45, 0.35, 1.5), cloth)
        solid("ball", (px, py, 1.65), (0.36,) * 3, cloth)


def shoot(out, build, size, height, rings=0, seed=2, draft=False, yaw=-122, drop=0.0):
    """Game camera with the building left of the inset; the closer picture looks from the left front."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    build()
    half = size / 2
    kit._ground(0)
    growth(size * 0.75, size / 6.0, rings, seed)
    big = size > 9
    tank_and_men(*((14.4, -6.2, 11.2, -10.2) if big else (8.2, -2.2, 5.4, -4.8)))
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy, sun.data.angle, sun.data.color = 3.6, 0.03, (1.0, 0.92, 0.82)
    sun.rotation_euler = (rad(46), 0, rad(35))
    bpy.context.collection.objects.link(sun)
    w = bpy.data.worlds.new("World")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.72, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    sc.world = w
    sc.render.engine = "CYCLES"
    sc.cycles.device, sc.cycles.use_denoising = "CPU", True
    sc.view_settings.view_transform = "Filmic"
    sc.view_settings.exposure = 0.35
    main, inset = out + ".main.png", out + ".inset.png"
    wide = size * 3.6 if big else 25
    span = wide * 36 / 50
    kit._camera((span * 0.152, -half * 0.05 + drop, height * 0.25), wide, 54, -90, 50)
    kit._render(main, 1280, 800, 12 if draft else 40)
    kit._camera((0, 0, height * 0.42), max(size * 1.05, height) * 2.4 + 2, 26, yaw, 60)
    kit._render(inset, 480, 360, 12 if draft else 40)
    subprocess.run([kit.MAGICK, main, "(", inset, "-bordercolor", "#c9c2b4", "-border", "3", ")", "-gravity", "NorthEast",
                    "-geometry", "+10+10", "-composite", out], check=True)
    os.remove(main); os.remove(inset)
    print("SKETCH", out)


def main(folder, table):
    """blender ... --python x.py -- A C draft"""
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for k in [a for a in args if a in table] or list(table):
        fn, size, h, extra = table[k]
        shoot(os.path.join(folder, k + ".png"), fn, size, h, seed=ord(k), draft="draft" in args, **extra)
