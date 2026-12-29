"""Sketches: how glass lines can lie on the four worms. The worm scripts are not changed: their build functions are run as they are, then the lines are laid on the skin.
blender --background -t 6 --python worm_glass.py -- <burrower|reclaimer|lasher|runner> <0|A|B|C> [draft] [near|game]     -> Saved/PurpleFaction/units/glass_lines/draw/<worm>_<letter>.<view>.png
0 = no lines, A = long cords, B = rings, C = a net that gathers at the jaws. The glass is the real shader (vein.osl = vein_shader.py)."""
import math, os, random, sys
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree
ROOT = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction\concepts"
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction\units\glass_lines\draw"
TEX = r"D:\UE5Projects\RTS_Survival\Saved"
sys.dont_write_bytecode = True
os.makedirs(OUT, exist_ok=True)
ARGS = sys.argv[sys.argv.index("--") + 1:]
WORM, LETTER, DRAFT = ARGS[0], ARGS[1], "draft" in ARGS
VIEWS = [v for v in ("near", "game") if v in ARGS] or ["near", "game"]
V = Vector


def load(path, stop):
    """The names of a worm script without its last part, which would render."""
    src = open(path, encoding="utf-8").read().split(stop)[0]
    folder = os.path.dirname(path)
    sys.path[:0] = [folder, ROOT]
    env = {"__file__": path, "__name__": "worm"}
    exec(compile(src, path, "exec"), env)
    return env


# ---------------------------------------------------------------- the worms: how to build them, where their middle line runs (last point = jaws)
def curve(points, radii, step):
    return [V(p) for p in points], list(radii), step


def burrower():
    env = load(os.path.join(ROOT, "07_burrower", "burrower.py"), "\nwhich = sys.argv")
    bez = env["bez"]
    front = bez([(-0.9, -0.5, -0.6), (-0.3, -0.3, 2.4), (0.6, 0.9, 4.0), (1.7, 0.1, 3.5)], 40)
    loop = bez([(-3.9, 0.6, -0.5), (-3.0, -0.2, 2.5), (-1.8, -0.9, 2.3), (-1.0, -0.6, -0.5)], 30)
    track = [V((-9.4 + i * 0.2, 1.45 * math.sin((-9.4 + i * 0.2) * 1.35 + 1.0), 0.0)) for i in range(34)]
    parts = [dict(path=front, r=(0.72, 0.52), mesh="worm", ends=(0.12, 0.985)), dict(path=loop, r=(0.34, 0.66), mesh="worm", ends=(0.13, 0.87)),
             dict(path=track, r=(0.2, 0.55), mesh="ridge", ends=(0.03, 0.97), trail=True)]
    return dict(build=env["build_a"], parts=parts, line=0.095, near=((-0.45, -0.3, 1.35), 13.0, 24, -54), game=(-1.2, 0.3, 0.8), tank=((6.3, 2.6), 200), men=[(-5.4, -2.9), (-4.5, -3.3), (-3.7, -2.8), (-2.9, -3.3)])


def reclaimer():
    env = load(os.path.join(ROOT, "round2", "10_reclaimer", "reclaimer2.py"), "\n# ------------------------------------------------------------------ run")
    body, _ = env["resample"]([(-3.6, 0.0, -1.6), (-3.55, 0.0, 0.6), (-2.9, 0, 2.9), (-1.35, 0, 4.25), (0.5, 0, 4.0), (1.75, 0, 2.95)], 81)
    tail, _ = env["resample"]([(-4.9, 1.0, -1.0), (-5.5, 1.2, 0.35), (-6.6, 1.4, 0.85), (-7.7, 1.5, 0.45)], 45)
    parts = [dict(path=body, r=lambda t: 1.15 - 0.22 * t ** 2, mesh="Trunk", ends=(0.14, 0.99), plates=9), dict(path=tail[::-1], r=lambda t: 0.45 + 0.47 * t, mesh="Trunk", ends=(0.06, 0.8), plates=5)]

    def build():
        """The sketch's own worm, but its closed shell gives way to flesh with separate plates of black volcanic glass on it."""
        env["build_D"]()
        for o in list(bpy.context.scene.collection.all_objects):
            if o.name.startswith(("Plate", "Edge")): bpy.data.objects.remove(o)
        for part in parts: armour(env, part, LETTER)
    return dict(build=build, parts=parts, line=0.118, near=((-0.6, -0.2, 2.0), 17.5, 20, -62), game=(-0.4, 0.2, 1.3))


def armour(env, part, letter):
    """Flesh trunk and plates. Where the seams between the plates are wide follows the lines: A along the body, B round it, C both."""
    path, count = part["path"], part["plates"]; fr = env["frames"](path); n = len(path) - 1
    noise = env["L"].Noise(5, 1.4)

    def at(x, a, f):                                          # x = 0..1 along, a = angle from the back, f = height in body radii
        i = min(int(x * n), n - 1); k = x * n - i; c = path[i].lerp(path[i + 1], k); s, u = fr[i][1].lerp(fr[i + 1][1], k), fr[i][2].lerp(fr[i + 1][2], k)
        return c + (u * math.cos(a) + s * math.sin(a)) * part["r"](x) * f
    rows, seg = n * 3, 120; rings = []
    for j in range(rows + 1):
        x = j / rows; ring = [at(x, k / seg * math.tau, 0.93 + 0.035 * math.cos(x * count * math.tau)) for k in range(seg)]
        rings.append([p + (p - at(x, 0, 0)).normalized() * 0.05 * float(noise(np.array(p[:], np.float32))) for p in ring])
    o = env["lathe"]("Trunk", rings, env["M"]["plate"])
    long_ = sum((b - a).length for a, b in zip(path[:-1], path[1:]))
    wide = dict(A=0.36, B=0.07, C=0.27).get(letter, 0.09); gap = dict(A=0.10, B=0.40, C=0.30).get(letter, 0.10)       # metres: seams along the body, seams round it
    ga = gap / long_ * count                                  # share of one ring
    split = dict(A=6, B=4, C=6).get(letter, 6); part["split"] = split
    verts, faces = [], []; mu, mv = 16, 22
    for q in range(count):
        for k in range(split):
            a0 = (k + (0.5 if letter in "AB" or (letter == "C" and q % 2) else 0.0)) / split * math.tau; first = len(verts)
            for i in range(mu + 1):
                for j in range(mv + 1):
                    x = (q + ga / 2 + (1 - ga) * i / mu) / count; half = wide / part["r"](min(x, 1)) / 2; a = a0 + half + (math.tau / split - 2 * half) * j / mv
                    ex, ey = min(i, mu - i) / mu * (1 - ga) * long_ / count, min(j, mv - j) / mv * (math.tau / split - 2 * half) * part["r"](min(x, 1))
                    edge = max(0.0, 1 - ex / 0.09) ** 2 + max(0.0, 1 - ey / 0.09) ** 2
                    # the tail end of a plate stands up like a roof tile
                    f = 0.985 + 0.085 * (1 - i / mu) + 0.03 * math.sin(j / mv * math.pi) - 0.16 * min(edge, 1.0) ** 1.0
                    verts.append(at(min(x, 1), a, f))
            for i in range(mu):
                for j in range(mv): t = first + i * (mv + 1) + j; faces.append((t, t + mv + 1, t + mv + 2, t + 1))
    o = env["T"].mesh_obj("Shell", [tuple(v) for v in verts], faces, bpy.data.materials.get("Volcanic") or volcanic(), 0)
    for f in o.data.polygons: f.use_smooth = True


def volcanic():
    m, x = osl_material("Volcanic", "volcanic.osl"); t = m.node_tree; s = t.nodes["Principled BSDF"]
    t.links.new(x.outputs["Colour"], s.inputs["Base Color"]); t.links.new(x.outputs["Nor"], s.inputs["Normal"])
    s.inputs["Roughness"].default_value, s.inputs["Metallic"].default_value = 0.13, 0.45
    x.inputs["Shimmer"].default_value = 0.16                  # the open sky of the sketch is far brighter than Paris at dusk
    return m


def osl_material(name, script):
    import cycles.osl
    m = bpy.data.materials.new(name); m.use_nodes = True
    x = m.node_tree.nodes.new("ShaderNodeScript"); x.mode = "EXTERNAL"; x.filepath = os.path.join(HERE, script); cycles.osl.update_script_node(x, lambda kind, text: print("OSL", kind, text))
    if not x.outputs: raise RuntimeError(script + " does not compile")
    return m, x


def lasher():
    env = load(os.path.join(ROOT, "13_lasher", "lasher.py"), "\nVIEWS = {")
    pts = [(-6.9, -2.4, 0.1), (-5.6, -0.9, 0.2), (-4.2, -2.2, 0.45), (-2.0, -2.5, 0.65), (0.8, -2.1, 0.75), (2.5, -1.2, 1.6), (2.2, 0.5, 2.35), (1.5, 1.9, 1.3), (-0.3, 2.3, 0.8), (-1.9, 1.7, 1.2),
           (-1.7, 0.1, 2.75), (-0.9, -1.6, 2.2), (0.4, -2.0, 1.9), (1.0, -1.1, 3.2), (0.2, 0.0, 4.1), (-1.4, 0.1, 4.5), (-2.4, 0.0, 4.2)]
    rad = [0.04, 0.16, 0.33, 0.5, 0.6, 0.62, 0.62, 0.62, 0.62, 0.62, 0.6, 0.58, 0.57, 0.57, 0.58, 0.6, 0.55]
    path, pr = env["smooth"](pts, rad, 0.11)
    parts = [dict(path=[V(p) for p in path], r=list(pr), mesh="body", ends=(0.09, 0.985), rings=list(range(24, len(path) - 6, 8)))]
    return dict(build=env["build_c"], parts=parts, line=0.098, near=((-0.75, -0.2, 2.25), 14.0, 27, -66), game=(-0.8, 0, 1.5))


def runner():
    env = load(os.path.join(ROOT, "19_root_runner", "sketch19.py"), "\nONLY = sys.argv")

    def helix(t):
        a, r = t * 2.6 * 2 * math.pi, 0.72 * min(1.0, 0.35 + t * 3, 0.35 + (1 - t) * 3)
        return V((-2.1 + 4.2 * t, math.sin(a) * r, 1.05 - math.cos(a) * r * 0.9))
    T = np.linspace(0, 1, 100)
    path = [helix(t) for t in T]
    trail = [V(tuple(p)) for p in env["spline"]([tuple(helix(0.02)), (-2.7, -0.1, 0.35)] + env["TRAIL"], 70)][::-1]
    parts = [dict(path=path, r=list(np.interp(T, [0, 0.2, 0.75, 1], [0.32, 0.44, 0.42, 0.24])), mesh="spiro", ends=(0.03, 0.965)), dict(path=trail, r=(0.32, 0.32), mesh="tail", ends=(0.03, 0.96), trail=True)]
    return dict(build=env["spirochete"], parts=parts, line=0.072, near=((-0.35, 0, 0.75), 9.6, 27, -66), game=(-1.3, 0.9, 0.6), tank=((-3.4, 6.0), 178), men=[(2.9, 1.9), (3.6, 2.3), (4.3, 1.8), (2.2, 2.5)])


# ---------------------------------------------------------------- laying lines on the skin
class Skin:
    """The skin of one part of a worm, told by (how far along the middle line in metres, angle round it)."""
    def __init__(self, part, inward):
        self.p, self.inward, self.trail = part["path"], inward, part.get("trail")
        n = len(self.p); r = part["r"]
        self.r = [r(i / (n - 1)) for i in range(n)] if callable(r) else list(r) if len(r) == n else [r[0] + (r[1] - r[0]) * i / (n - 1) for i in range(n)]
        self.run = [0.0]
        for a, b in zip(self.p[:-1], self.p[1:]): self.run.append(self.run[-1] + (b - a).length)
        self.long = self.run[-1]
        self.f, last = [], None                                    # a frame that does not twist; "up" starts as far up as it can
        for i in range(n):
            t = (self.p[min(i + 1, n - 1)] - self.p[max(i - 1, 0)]).normalized()
            u = last or (V((0, 0, 1)) if abs(t.z) < 0.9 else V((-1, 0, 0)))
            u = (u - t * u.dot(t)).normalized(); last = u
            self.f.append((t, u, t.cross(u)))
        verts, faces = [], []
        for o in bpy.context.scene.collection.all_objects:
            if o.type == "MESH" and o.name.split(".")[0] == part["mesh"]:
                k = len(verts); verts += [o.matrix_world @ v.co for v in o.data.vertices]; faces += [[k + i for i in f.vertices] for f in o.data.polygons]
        self.tree = BVHTree.FromPolygons(verts, faces)

    def back(self, s):
        """The angle of the middle of the back, as the plates count it (their frame leans on the Y axis, this one is carried along)."""
        i, _ = self.index(s); t, u, w = self.f[i]; side = V((0, 1, 0)); side = (side - t * side.dot(t)).normalized(); up = side.cross(t) * -1
        return math.atan2(up.dot(w), up.dot(u))

    def index(self, s):
        s = min(max(s, 0), self.long); i = int(np.searchsorted(self.run, s)) - 1; i = min(max(i, 0), len(self.p) - 2)
        return i, (s - self.run[i]) / max(self.run[i + 1] - self.run[i], 1e-6)

    def radius(self, s):
        i, k = self.index(s); return self.r[i] * (1 - k) + self.r[i + 1] * k

    def ray(self, s, a):
        i, k = self.index(s); c = self.p[i].lerp(self.p[i + 1], k)
        t, u, w = [x.lerp(y, k).normalized() for x, y in zip(self.f[i], self.f[i + 1])]
        d = u * math.cos(a) + w * math.sin(a); r = self.radius(s)
        hit = self.tree.ray_cast(c + d * r * 1.45, -d, r * 1.4) if self.inward else self.tree.ray_cast(c, d, r * 1.9)
        return c, d, hit[3] and (hit[3] if not self.inward else r * 1.45 - hit[3]) or r, t


LINES = []          # (points, normals out of the skin, radii, closed)


def lay(skin, track, size, closed=False, sink=(True, True)):
    """track: [(s, angle), ...] fine enough; size(k) = line radius at 0..1."""
    # even spacing of about a third of the line
    pts = [skin.ray(s, a) for s, a in track]
    d = np.array([p[2] for p in pts]); n = len(d)
    w = max(1, int(round((0.07 if skin.trail else 0.16) / max((pts[1][0] + pts[1][1] * d[1] - pts[0][0] - pts[0][1] * d[0]).length, 0.01))))       # the line spans small dents of the skin
    ker = np.hanning(2 * w + 3)[1:-1]; ker /= ker.sum()
    d = np.convolve(np.pad(d, w, mode="wrap" if closed else "edge"), ker, "valid")[:n]
    points, normals, radii = [], [], []
    for k, (c, dirn, _, _) in enumerate(pts):
        x = k / (n - 1); r = size(x); end = 1.0
        if not closed:
            arc = min(x if sink[0] else 1, (1 - x) if sink[1] else 1) * n
            end = min(1.0, arc / 9)
        points.append(c + dirn * (d[k] + r * ((0.10 if skin.trail else 0.28 if closed and WORM == "lasher" else -0.12) - 1.2 * (1 - end)))); normals.append(dirn); radii.append(r * (0.45 + 0.55 * end))
    LINES.append((points, normals, radii, closed))


def track(skin, s0, s1, angle, step=0.035):
    n = max(8, int(abs(s1 - s0) / step))
    return [(s0 + (s1 - s0) * i / n, angle((i / n))) for i in range(n + 1)]


def long_cords(skin, part, size, k):
    """A: some cords from tail to jaws, a little uneven, closer together at both ends."""
    s0, s1 = [e * skin.long for e in part["ends"]]
    n = part.get("split") or (2 if part.get("trail") else 5)
    for j in range(n):
        a0 = (j + 0.5) / n * math.tau if n > 2 else (-0.55, 0.55)[j]
        if "split" in part: lay(skin, track(skin, s0, s1, lambda x: skin.back(s0 + (s1 - s0) * x) + (j + 0.5) / n * math.tau + 0.03 * math.sin(x * skin.long * 2 + j)), lambda x: size * (0.85 + 0.3 * x)); continue
        turn = 2.2 if part.get("trail") and WORM == "runner" else 0
        lay(skin, track(skin, s0, s1, lambda x: a0 + turn * x * 3 + 0.15 * math.sin(x * skin.long * 1.3 + j * 2.1)), lambda x: size * (0.72 + 0.42 * x))


def rings(skin, part, size, k):
    """B: closed rings between the segments."""
    s0, s1 = [e * skin.long for e in part["ends"]]
    at = [skin.long * i / part["plates"] for i in range(1, part["plates"])] if "plates" in part else [skin.run[i] for i in part["rings"]] if "rings" in part else list(np.arange(s0 + 0.12, s1 - 0.05, 0.62 if WORM == "runner" else 0.66))
    for j, s in enumerate(at):
        if not s0 <= s <= s1: continue
        r = skin.radius(s); n = max(24, int(r * math.tau / 0.035)); r_ = size * min(1.0, 0.45 + 0.8 * r / 0.6) * (1.0 if WORM != "reclaimer" else 1.05)
        lay(skin, [(s + 0.03 * math.sin(3 * i / n * math.tau + j), i / n * math.tau) for i in range(n)], lambda x: r_, closed=True)


def net(skin, part, size, k):
    """C: thick stems behind the jaws that branch towards the tail and are tied together here and there."""
    s0, s1 = [e * skin.long for e in part["ends"]]
    rng, long_ = random.Random(11 + k), s1 - s0
    if "split" in part:                                           # in the seams between the plates: a ring in every seam round the body, and pieces along it that shift from ring to ring
        P, n = part["plates"], part["split"]; L_ = skin.long / P
        for q in range(P + 1):
            s, grow_ = q * L_, 0.55 + 0.75 * q / P               # thin at the tail, thick at the jaws
            if s0 <= s <= s1:
                m = max(24, int(skin.radius(s) * math.tau / 0.035)); lay(skin, [(s, i / m * math.tau) for i in range(m)], lambda x: size * grow_ * 0.85, closed=True)
            for j in range(n):
                a, b = max(s, s0), min(s + L_, s1)
                if q == P or b - a < 0.3: continue
                lay(skin, track(skin, a, b, lambda x: skin.back(a + (b - a) * x) + (j + (0.5 if q % 2 else 0.0)) / n * math.tau), lambda x: size * grow_, sink=(False, False))
        return
    if part.get("trail"):
        stems, forks = 1, [0.12, 0.42, 0.70]
    else:
        stems, forks = 3, [0.16, 0.40, 0.66] if long_ > 3 else [0.22, 0.6]
        if long_ > 12: forks = [0.10, 0.42]
        if WORM == "runner": forks = [0.30]

    def wave(s, seed): return 0.13 * math.sin(s * 1.9 + seed) + 0.05 * math.sin(s * 4.1 + seed * 2)
    alive = []

    def grow(x0, a0, a1, level, seed):
        """x counts from the jaws (0) to the tail (1); the angle moves from a0 to a1 just behind the fork."""
        x1 = forks[level] + rng.uniform(-0.04, 0.04) if level < len(forks) else 1.0 - rng.uniform(0, 0.16)
        x1 = max(x1, x0 + 0.06)
        soft = min(0.75 / long_, (x1 - x0) * 0.8)

        def angle(x):
            q = min(max((x - x0) / soft, 0), 1); return a0 + (a1 - a0) * q * q * (3 - 2 * q) + wave(x * long_, seed) * min(1, (x - x0) * long_ / 0.5) * min(1, max((x1 - x) * long_ / 0.5, 0) if level < len(forks) else 1)
        thick = size * (1.30, 0.98, 0.76, 0.62, 0.54)[level]
        nxt = size * (1.30, 0.98, 0.76, 0.62, 0.54)[min(level + 1, 4)] * 1.05
        lay(skin, track(skin, s1 - x0 * long_, s1 - x1 * long_, lambda f: angle(x0 + (x1 - x0) * f)), lambda f: thick + (nxt - thick) * f, sink=(level == 0, level == len(forks)))
        alive.append((x0 + soft, x1, angle))
        if level < len(forks):
            wide = math.tau / stems / 2 ** (level + 1) * (0.5 if stems > 1 else 0.38)
            for side in (-1, 1): grow(x1, a1, a1 + side * wide * rng.uniform(0.85, 1.1), level + 1, rng.uniform(0, 9))
    for j in range(stems):
        a = (j + 0.15) / stems * math.tau if stems > 1 else 0.0
        grow(0.0, a, a, 0, rng.uniform(0, 9))
    # ties: slanting, thin
    for _ in range(5 if stems > 1 else 1):
        x = rng.uniform(0.2, 0.85); near = sorted((((f(x) + math.pi) % math.tau) - math.pi, f) for a, b, f in alive if a < x < b - 0.02)
        if len(near) < 3: continue
        i = rng.randrange(len(near) - 1); (a, f), (b, g) = near[i], near[i + 1]; dx = 0.35 / long_ * rng.choice((-1, 1))
        b = near[i + 1][0]; n = max(10, int((b - a) * skin.radius(s1 - x * long_) / 0.035))
        lay(skin, [(s1 - (x + dx * i / n) * long_, a + (b - a) * i / n + 0.05 * math.sin(i / n * 6)) for i in range(n + 1)], lambda f: size * 0.45, sink=(False, False))


def tubes(mat):
    """The lines as one mesh each: U once round (the seam lies in the flesh), V in metres along them."""
    for j, (p, nor, rad, closed) in enumerate(LINES):
        n, m = len(p), 20
        q = [p[i].copy() for i in range(n)]
        run = [0.0]
        for i in range(1, n + (1 if closed else 0)): run.append(run[-1] + (q[i % n] - q[i - 1]).length)
        verts, faces, uv = [], [], []
        for i in range(n):
            t = ((q[(i + 1) % n] - q[i - 1]) if closed else (q[min(i + 1, n - 1)] - q[max(i - 1, 0)])).normalized()
            o = (nor[i] - t * nor[i].dot(t)).normalized(); s = t.cross(o)
            for a in range(m):
                w = a / m * math.tau; verts.append(q[i] - o * math.cos(w) * rad[i] + s * math.sin(w) * rad[i])
        start = j * 0.37
        for i in range(n if closed else n - 1):
            for a in range(m):
                b = (a + 1) % m; k = (i + 1) % n
                faces.append((i * m + a, k * m + a, k * m + b, i * m + b)); uv += [(a / m, start + run[i]), (a / m, start + run[i + 1]), ((a + 1) / m, start + run[i + 1]), ((a + 1) / m, start + run[i])]
        me = bpy.data.meshes.new("Vein"); me.from_pydata([tuple(v) for v in verts], [], faces); me.update()
        me.uv_layers.new(name="UVMap").data.foreach_set("uv", np.array(uv, np.float32).ravel())
        me.polygons.foreach_set("use_smooth", [True] * len(faces)); me.materials.append(mat)
        ob = bpy.data.objects.new("Vein", me); bpy.context.collection.objects.link(ob)


def bed(names):
    """The skin is dug out under every line and swells to a lip on both sides of it."""
    total = sum(len(l[0]) for l in LINES)
    if not total: return
    tree, rad = KDTree(total), []
    for p, _, r, _ in LINES:
        for a, b in zip(p, r): tree.insert(a, len(rad)); rad.append(b)
    tree.balance()
    for o in bpy.context.scene.collection.all_objects:
        if o.type != "MESH" or o.name.split(".")[0] not in names: continue
        me = o.data; n = len(me.vertices); co, nor = np.empty(n * 3, np.float32), np.empty(n * 3, np.float32)      # read once: writing one point makes Blender work out all normals again
        me.vertices.foreach_get("co", co); me.vertices.foreach_get("normal", nor); co, nor = co.reshape(-1, 3), nor.reshape(-1, 3); m = np.array(o.matrix_world); far = co @ m[:3, :3].T + m[:3, 3]
        hits = [tree.find(w)[1:] for w in far.tolist()]; r = np.array([rad[i] for i, _ in hits]); x = np.array([d for _, d in hits]) / r
        move = r * (0.62 * np.exp(-((x - 1.40) / 0.50) ** 2) - 0.9 * np.sqrt(np.clip(1 - (x / 0.95) ** 2, 0, None)))
        me.vertices.foreach_set("co", (co + nor * move[:, None]).astype(np.float32).ravel())
        me.update()


# ---------------------------------------------------------------- materials and light: as dark and wet as in the glass test
def image(t, path, scale, data=True):
    N, K = t.nodes.new, t.links.new
    n, m, w = N("ShaderNodeTexImage"), N("ShaderNodeMapping"), N("ShaderNodeNewGeometry")
    n.image = bpy.data.images.load(path, check_existing=True); n.image.colorspace_settings.name = "Non-Color" if data else "sRGB"; n.image.alpha_mode = "CHANNEL_PACKED"
    n.projection, n.projection_blend = "BOX", 0.35
    m.inputs["Scale"].default_value = (scale,) * 3; K(w.outputs["Position"], m.inputs["Vector"]); K(m.outputs[0], n.inputs["Vector"])
    return n


def wet_flesh(name, tone=(0.013, 0.0055, 0.017), ridge=(0.062, 0.017, 0.072), scale=0.42, bump=0.06, rough=(0.52, 0.36)):
    m = bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; N, K = t.nodes.new, t.links.new; s = t.nodes["Principled BSDF"]
    a, b = image(t, os.path.join(TEX, r"Paris\death2\look\tex\T_PD_Wet_Fold.png"), scale), image(t, os.path.join(TEX, r"Paris\death2\look\tex\T_PD_Wet_Fold.png"), scale * 0.37)
    sa, sb, mix = N("ShaderNodeSeparateColor"), N("ShaderNodeSeparateColor"), N("ShaderNodeMath"); mix.operation = "MULTIPLY_ADD"; mix.inputs[1].default_value = 0.6
    K(a.outputs[0], sa.inputs[0]); K(b.outputs[0], sb.inputs[0])
    half = N("ShaderNodeMath"); half.operation = "MULTIPLY"; half.inputs[1].default_value = 0.4; K(sb.outputs[2], half.inputs[0]); K(sa.outputs[2], mix.inputs[0]); K(half.outputs[0], mix.inputs[2])
    col = N("ShaderNodeValToRGB"); e = col.color_ramp.elements; e[0].position, e[0].color, e[1].position, e[1].color = 0.22, (*tone, 1), 0.85, (*ridge, 1)
    K(mix.outputs[0], col.inputs[0]); K(col.outputs[0], s.inputs["Base Color"])
    r = N("ShaderNodeMapRange"); r.inputs[1].default_value, r.inputs[2].default_value, r.inputs[3].default_value, r.inputs[4].default_value = 0.35, 0.8, rough[0], rough[1]
    K(mix.outputs[0], r.inputs[0]); K(r.outputs[0], s.inputs["Roughness"])
    q = N("ShaderNodeBump"); q.inputs["Strength"].default_value, q.inputs["Distance"].default_value = 0.8, bump; K(mix.outputs[0], q.inputs["Height"]); K(q.outputs[0], s.inputs["Normal"])
    s.inputs["Metallic"].default_value = 0.12
    return m


def aged(m, dark, pale):
    """Old horn: stained, grooved, not the clean ivory of the first sketches."""
    t = m.node_tree; s = t.nodes["Principled BSDF"]
    if s.inputs["Base Color"].links: return
    N, K = t.nodes.new, t.links.new; n, r, b, w = N("ShaderNodeTexNoise"), N("ShaderNodeValToRGB"), N("ShaderNodeBump"), N("ShaderNodeNewGeometry")
    n.inputs["Scale"].default_value, n.inputs["Detail"].default_value, n.inputs["Distortion"].default_value = 1.7, 10, 0.4; K(w.outputs["Position"], n.inputs["Vector"])
    e = r.color_ramp.elements; e[0].position, e[0].color, e[1].position, e[1].color = 0.20, dark, 0.66, pale; K(n.outputs[0], r.inputs[0]); K(r.outputs[0], s.inputs["Base Color"])
    b.inputs["Strength"].default_value, b.inputs["Distance"].default_value = 0.7, 0.04; K(n.outputs[0], b.inputs["Height"]); K(b.outputs[0], s.inputs["Normal"]); s.inputs["Roughness"].default_value = 0.5


def glass_line(size):
    m, x = osl_material("GlassVein", "vein.osl"); t = m.node_tree; N, K = t.nodes.new, t.links.new; s = t.nodes["Principled BSDF"]
    uv, tan = N("ShaderNodeUVMap"), N("ShaderNodeTangent"); uv.uv_map = "UVMap"; tan.direction_type, tan.uv_map = "UV_MAP", "UVMap"
    K(uv.outputs[0], x.inputs["Uv"]); K(tan.outputs[0], x.inputs["Tan"]); x.inputs["LineRadius"].default_value = size * 100
    K(x.outputs["Colour"], s.inputs["Base Color"]); K(x.outputs["Glow"], s.inputs["Emission Color"]); K(x.outputs["Nor"], s.inputs["Normal"])
    s.inputs["Emission Strength"].default_value = 3.0; s.inputs["Roughness"].default_value = 0.10; s.inputs["Metallic"].default_value = 0.35; s.inputs["IOR"].default_value = 1.33
    return m


def ground():
    bpy.ops.mesh.primitive_plane_add(size=300, location=(0, 0, -0.02)); o = bpy.context.object
    m = bpy.data.materials.new("Street"); m.use_nodes = True; t = m.node_tree; N, K = t.nodes.new, t.links.new; s = t.nodes["Principled BSDF"]
    d = image(t, os.path.join(TEX, r"Berlin\textures\T_Berlin_BerlinCobble_D.png"), 0.24, False); d.projection = "FLAT"
    n, mix, w = N("ShaderNodeTexNoise"), N("ShaderNodeMix"), N("ShaderNodeNewGeometry"); n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = 0.16, 8
    r = N("ShaderNodeValToRGB"); r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = 0.38, 0.66
    r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = (0.30, 0.26, 0.22, 1), (0.80, 0.76, 0.70, 1)
    mix.data_type, mix.blend_type = "RGBA", "MULTIPLY"; mix.inputs[0].default_value = 1
    K(w.outputs["Position"], n.inputs["Vector"]); K(n.outputs[0], r.inputs[0]); K(d.outputs[0], mix.inputs[6]); K(r.outputs[0], mix.inputs[7]); K(mix.outputs[2], s.inputs["Base Color"])
    s.inputs["Roughness"].default_value = 0.85
    b = N("ShaderNodeBump"); b.inputs["Strength"].default_value, b.inputs["Distance"].default_value = 0.6, 0.03; K(d.outputs[0], b.inputs["Height"]); K(b.outputs[0], s.inputs["Normal"])
    o.data.materials.append(m)


def light():
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN")); sun.data.energy, sun.data.angle, sun.data.color = 3.1, 0.03, (1.0, 0.80, 0.60)
    sun.rotation_euler = (math.radians(56), 0, math.radians(38)); bpy.context.collection.objects.link(sun)
    w = bpy.data.worlds.new("Dusk"); w.use_nodes = True; t = w.node_tree; N, K = t.nodes.new, t.links.new
    c, sep, r, n, mix = N("ShaderNodeTexCoord"), N("ShaderNodeSeparateXYZ"), N("ShaderNodeValToRGB"), N("ShaderNodeTexNoise"), N("ShaderNodeMix")
    K(c.outputs["Generated"], sep.inputs[0]); K(sep.outputs["Z"], r.inputs[0]); e = r.color_ramp.elements
    e[0].position, e[0].color, e[1].position, e[1].color = 0.0, (0.62, 0.50, 0.44, 1), 0.75, (0.17, 0.20, 0.31, 1)
    n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = 3.0, 6; mix.data_type, mix.blend_type = "RGBA", "OVERLAY"; mix.inputs[0].default_value = 0.8
    K(c.outputs["Generated"], n.inputs["Vector"]); K(r.outputs[0], mix.inputs[6]); K(n.outputs[0], mix.inputs[7]); K(mix.outputs[2], t.nodes["Background"].inputs[0]); t.nodes["Background"].inputs[1].default_value = 0.75
    bpy.context.scene.world = w


# ---------------------------------------------------------------- one picture
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.render.engine, bpy.context.scene.cycles.device, bpy.context.scene.cycles.shading_system = "CYCLES", "CPU", True
W = globals()[WORM]()
import kit
KEEP = os.path.join(OUT, "bodies", WORM + ".blend")               # sculpting a worm takes minutes, so the bare body is kept (the Reclaimer's plates differ per letter)
if WORM != "reclaimer" and os.path.exists(KEEP): bpy.ops.wm.open_mainfile(filepath=KEEP)
else:
    W["build"]()
    if WORM != "reclaimer": os.makedirs(os.path.dirname(KEEP), exist_ok=True); bpy.ops.wm.save_as_mainfile(filepath=KEEP, copy=True)
bpy.context.scene.render.engine, bpy.context.scene.cycles.device, bpy.context.scene.cycles.shading_system = "CYCLES", "CPU", True
for o in list(bpy.context.scene.collection.all_objects):          # the old block tank and block men go; better ones come
    if W.get("tank") and o.type in ("MESH", "CURVE") and o.data.materials and o.data.materials[0] and o.data.materials[0].name.startswith(("TankOlive", "Track", "Cloth", "Helmet")): bpy.data.objects.remove(o)
bpy.context.view_layer.update()
names = {p["mesh"] for p in W["parts"]}
if LETTER != "0":
    for k, part in enumerate(W["parts"]):
        size = W["line"] * (0.8 if part.get("trail") else 1.0) * (1.0 if LETTER == "A" else 0.92 if LETTER == "B" else 0.95)
        dict(A=long_cords, B=rings, C=net)[LETTER](Skin(part, W.get("inward", False)), part, size, k)
    bed(names); tubes(glass_line(W["line"]))
skin, under = wet_flesh("WetSkin"), wet_flesh("WetUnder", (0.009, 0.005, 0.012), (0.036, 0.013, 0.042), 0.5, 0.05, (0.62, 0.45))
for o in bpy.context.scene.collection.all_objects:
    if o.type in ("MESH", "CURVE"):
        for i, m in enumerate(o.data.materials):
            if not m: continue
            if m.name.startswith(("Flesh", "Skin", "Plate", "Soft", "Cord")): o.data.materials[i] = skin
            elif m.name.startswith("Growth"): o.data.materials[i] = under
            elif m.name.startswith(("Slab", "Cobble")): m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.085, 0.072, 0.060, 1)
            elif m.name.startswith("Cloth"): m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.10, 0.092, 0.062, 1)
            elif m.name.startswith(("Horn", "Bone")):
                aged(m, (0.030, 0.018, 0.016, 1), (0.23, 0.175, 0.115, 1))
            elif m.name.startswith("DullHorn"): aged(m, (0.022, 0.010, 0.018, 1), (0.115, 0.075, 0.075, 1))
            elif m.name.startswith("Tear"): m.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 0.10; m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.09, 0.008, 0.11, 1)
if W.get("tank"):
    sys.path.insert(0, os.path.join(ROOT, "08_husk_tank")); sys.path.insert(0, os.path.join(ROOT, "13_lasher"))
    import tanks, frame
    root = tanks.tank("pz4"); root.location = (*W["tank"][0], 0); root.rotation_euler = (0, 0, math.radians(W["tank"][1]))
    cloth, helm = kit.plain((0.075, 0.075, 0.055), 0.9, name="Cloth"), kit.plain((0.05, 0.055, 0.042), 0.6, 0.3, "Helmet")
    for x, y in W["men"]: frame.men((x, y), 1)
ground(); light()
sc = bpy.context.scene
sc.render.engine, sc.cycles.device, sc.cycles.use_denoising = "CYCLES", "CPU", True
sc.cycles.shading_system = True
sc.cycles.max_bounces, sc.cycles.diffuse_bounces, sc.cycles.glossy_bounces, sc.cycles.adaptive_threshold = 3, 2, 2, 0.04
sc.cycles.caustics_reflective = sc.cycles.caustics_refractive = False
sc.view_settings.view_transform = "Standard"; sc.render.image_settings.file_format = "OPEN_EXR"; sc.render.image_settings.color_depth = "16"


def shoot(path, w, h, samples):
    """Blender's film look bleaches a dark red to pink; this is the curve of the shader preview, close to Unreal's."""
    raw = path.replace(".png", ".exr"); kit._render(raw, w, h, samples)
    i = bpy.data.images.load(raw); a = np.array(i.pixels[:], np.float32).reshape(h, w, 4); c = np.clip(a[..., :3], 0, None) * EXPOSE
    c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14); a[..., :3] = np.clip(c, 0, 1) ** (1 / 2.2); a[..., 3] = 1
    o = bpy.data.images.new("out", w, h); o.colorspace_settings.name = "Non-Color"; o.pixels.foreach_set(a.ravel()); o.filepath_raw = path; o.file_format = "PNG"; o.save(); os.remove(raw)


EXPOSE = 1.25
for view in VIEWS:
    path = os.path.join(OUT, "%s_%s.%s.png" % (WORM, LETTER, view))
    if view == "near":
        aim, dist, pitch, yaw = W["near"]; kit._camera(aim, dist, pitch, yaw, 50); shoot(path, int((590 if DRAFT else 800)), int((410 if DRAFT else 556)), 20 if DRAFT else 40)
    else:                                                         # the player's picture, pixel for pixel: 1080p, 90 degrees wide, 27 m away, 56 degrees down
        kit._camera(W["game"], 27, 56, -90, 18.0); cam = sc.camera.data; cam.sensor_width = 36.0
        # lens for 90 degrees over 1920 pixels, but only the middle of the picture is drawn
        cam.lens = 18.0 * 1920 / 780
        shoot(path, 780, 440, 20 if DRAFT else 40)
print("WORM_DONE", WORM, LETTER)
