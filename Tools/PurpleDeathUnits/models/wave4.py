"""Burster (sketch 05C) and the growth that rides on a taken T-34 (08A). Used by build_units.py, which hands over its helpers with take(). Blender metres, +X forward, +Y left."""
import json
import math

import bmesh
import bpy
import numpy as np

import rig_lib as R

V = lambda *a: np.array(a, float)
unit = lambda v: np.asarray(v, float) / np.linalg.norm(v)
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((np.asarray(x, float) - a) / (b - a), 0, 1))


def take(names):
    globals().update({k: names[k] for k in ("glass_level", "shield", "round_dir", "DRAFT", "ARGS")})
    globals()["star"] = names["wave2"].star


def bubble(centre, half, level, low):
    """Smooth blown glass, without the part below `low` that lies in the flesh."""
    bm = bmesh.new()
    if level < 3:
        bmesh.ops.create_icosphere(bm, subdivisions=(4, 3, 2)[level], radius=1)
    else:
        bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1.01)
    for v in bm.verts:
        v.co = [c + h * q for c, h, q in zip(centre, half, v.co)]
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if max(v.co.z for v in f.verts) < low], context="FACES")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new("bubble%d" % level)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("bubble%d" % level, mesh)
    bpy.context.collection.objects.link(obj)
    n = sum((np.array(f.normal) @ (np.array(f.center) - centre)) for f in mesh.polygons)
    if n < 0:
        mesh.flip_normals()
    R.lib.unwrap(obj, margin=.01, angle=60)
    return obj


# ------------------------------------------------------------------------------------------------ burster
def burster():
    """Paramecium: a slipper that skates on its fringe of hairs. Behind, its skin has torn over a bladder of glass in which the charge can be seen."""
    G = R.start("Burster", ["Flesh", "Glass", "Wound"])
    lib = R.lib
    R.corners.pane = 1e6                                                          # blown glass: no flat panes
    centre, half = V(-.50, 0, .84), V(.86, .74, .66)
    rig = R.Rig()
    rig.add("body", "root", (0, 0, .55))
    rig.add("head", "body", (.45, 0, .66))
    rig.add("swell", "body", centre)
    rig.add("tail_01", "body", (-1.22, 0, .62))
    b = G["RealBody"]((-2.0, -1.25, .02), (1.9, 1.25, 1.75), .0165, 5)
    b.ellipsoid((-.46, 0, .56), (.96, .80, .40), k=.10)                           # the cradle
    b.ellipsoid((.62, .02, .64), (.82, .44, .33), k=.35)                          # snout
    b.ellipsoid((1.18, .0, .60), (.34, .27, .20), k=.25)
    b.tube([(-1.15, 0, .60), (-1.62, 0, .56), (-1.84, 0, .60)], [.30, .13, .05], k=.25)
    groove = [V(*b.project(V(x, y, 1.4))) for x, y in ((1.22, -.09), (1.04, -.12), (.86, -.13), (.70, -.11))]      # mouth: a trough with one closed lip round it
    rim = []
    for i in range(14):
        t = i / 14 * math.tau
        rim.append(V(*b.project(V(.96 + .36 * math.cos(t), -.115 + .155 * math.sin(t) + .02 * math.cos(t), 1.4))))
    b.tube(rim + rim[:2], [.050] * 16, k=.09, vess=.4)
    b.tube([q + V(0, 0, .02) for q in groove], [.055, .085, .085, .060], k=.06, carve=True)
    on = lambda a, h, out=1.0: centre + V(math.cos(a) * math.sqrt(max(0, 1 - h * h)), math.sin(a) * math.sqrt(max(0, 1 - h * h)), h) * half * out
    b.tube([on(t, .985 - .0 * t, 1.0) for t in (0, 2.1, 4.2)] + [on(0, .985)], [.09] * 4, k=.10)
    lines = []
    for i, (a0, twist) in enumerate(((.10, .1), (.85, -.2), (1.75, .15), (2.62, -.1), (3.45, .2), (4.35, -.15), (5.25, .15))):
        lines.append([on(a0 + twist * math.sin(3 * h), h, 1.012) for h in (-.42, -.12, .18, .46, .72, .90, .985)])
        path, r, _l = G["spread"](lines[-1], [.21, .115, .078, .062, .066, .085, .115], 17)
        b.tube(path, r, k=.075, vess=.55)
    for i, (a0, a1, h0, h1) in enumerate(((.10, .85, .50, .36), (.85, 1.75, .28, .44), (1.75, 2.62, .52, .34), (2.62, 3.45, .30, .46), (3.45, 4.35, .50, .32), (4.35, 5.25, .36, .50), (5.25, 6.38, .30, .48))):
        arc = [on(a0 + (a1 - a0) * t, h0 + (h1 - h0) * t - .10 * math.sin(math.pi * t), 1.006) for t in (0, .25, .5, .75, 1)]      # threads that still hold between the strands
        path, r, _l = G["spread"](arc, [.060, .034, .026, .034, .060], 11)
        b.tube(path, r, k=.045, vess=.5)
    b.ellipsoid(on(3.5, .95, .985), (.27, .27, .085), k=.10)                      # patch that carries the star
    b.mould(.012, G["Noise"](5, 3.0))
    for i in range(12):
        a = i / 12 * math.tau
        b.vessel((-.46 + .92 * math.cos(a), .78 * math.sin(a), .52), lambda p: (0, 0, 1), .55, .030, k=.03, branches=2, step=.05, wander=.4)
    for i in range(6):
        b.vessel((.35 + .15 * i, (.36 - .03 * i) * (-1) ** i, .70), lambda p: (1, 0, .1), .7, .026, k=.03, branches=1, step=.05, wander=.45)
    top = V(*b.project(V(.98, .20, 1.3)))                                         # the second water pump of the animal, on the snout: raised, not glowing
    for i in range(7):
        a = i / 7 * math.tau
        b.tube([V(*b.project(top + V(math.cos(a) * r, math.sin(a) * r, 0))) for r in (.03, .10, .19)], [.040, .032, .010], k=.02, vess=.8)
    pieces = []

    def add(piece, part, weights):
        piece.part = part
        pieces.append(R.weigh(piece, weights))
    rng = np.random.default_rng(8)
    feet, spikes, shade = {}, [], G["skin_relief"](.10, 60)
    pale = lambda p, s, a, r: (0 * s, .55 + .45 * s, 0 * s)
    wide = lambda x: float(np.interp(x, (-1.5, -1.25, -.95, -.45, .1, .5, .9, 1.25, 1.5), (.18, .46, .70, .82, .66, .48, .40, .28, .16)))
    for name, way in (("l", 1), ("r", -1)):
        for i in range(14):
            x = 1.34 - i * (2.66 / 13)
            bone = "cilia_%s_%02d" % (name, i + 1)
            root = V(*b.project(V(x, way * (wide(x) + .02), .46)))
            rig.add(bone, "body", root)
            turn = .55 * (x + .1) / 1.4                                           # forward ones point forward, those behind to the rear
            for j in range(5):
                dx = (j - 2) * .042 + rng.uniform(-.015, .015)
                z0 = .46 + (.0, .16, -.06, .26, -.08, .12, .02)[j] + rng.uniform(-.02, .02)
                start = V(*b.project(V(x + dx, way * (wide(x + dx) + .05), z0)))
                long = .30 + .06 * rng.uniform(-1, 1) + .10 * (j == 2)
                out = unit(V(turn - .10 + dx * 2.2, way, 0))
                foot = V(*(start + out * long)[:2], 0 if j == 0 else rng.uniform(.01, .10) + .22 * (z0 > .6))
                if j == 0:
                    feet[bone] = R.ue(foot)
                middle = (start + foot) / 2 + out * .07 + V(0, 0, .10)
                inside = start - V(0, way * .05, 0)
                thick = .034 if j == 0 else .024
                if j == 0:
                    spikes.append((bone, [start, middle, foot]))
                add(G["tube"]("Flesh", [inside, start, middle, foot], [thick * .7, thick, thick * .72, .004], 5 if j else 6, 4 if j else 5, pale, order=(.5, 1)), "hairs" if j == 0 else "fine", bone)
    for i in range(12):                                                           # the tuft behind, which steers
        a = i / 12 * math.tau
        e = V(0, math.cos(a), math.sin(a))
        s = V(-1.74, 0, .585) + e * .045
        t = s + V(-rng.uniform(.42, .66), 0, .02) + e * rng.uniform(.14, .30)
        t[2] = max(t[2], .04)
        add(G["tube"]("Flesh", [s + V(.08, 0, 0), s, (s + t) / 2 + V(0, 0, .06), t], [.020, .032, .024, .004], 6, 4, pale, order=(.7, 1)), "tuft", "tail_01")
    for i in range(16):                                                           # short bristles on the rim of the glass and the lips
        a = (i + .5) / 16 * math.tau
        s = V(*b.project(on(a, -.16, 1.16)))
        o = unit(V(*b.normal(s)) + V(0, 0, .35))
        add(G["tube"]("Flesh", [s - o * .05, s + o * .10, s + o * .24 + V(-.05, 0, .03)], [.026, .024, .004], 4, 4, pale, order=(.5, .9)), "bristles", "body")
    inside = lambda c: 1 - np.linalg.norm((c - centre) / half, axis=1)
    keep = lambda c: ~((inside(c) > .035) & (c[:, 2] > .52))
    flesh = G["flesh_body"](b, 6400, .22, 17, lambda p: np.clip(.5 - p[:, 0] / 3.4, 0, 1), keep=keep, soft=lambda p: np.where(p[:, 2] > .95, .6, .9), rope=(.050, .011))
    q = lib.coords(flesh.low)
    away = np.linalg.norm((q - centre) / half, axis=1)
    net = smooth(.60, .84, q[:, 2]) * np.maximum(smooth(1.30, 1.12, away), smooth(1.10, 1.25, q[:, 2]))
    nose, tail = smooth(.28, .72, q[:, 0]) * (1 - net), smooth(-1.18, -1.52, q[:, 0]) * (1 - net)
    add(flesh, "flesh", dict(body=1 - net - nose - tail, swell=net, head=nose, tail_01=tail))
    pieces.insert(0, pieces.pop())
    at = V(*b.project(on(3.5, .95, 1.25)))
    out = unit(V(*b.normal(at)) + V(0, 0, .5))
    add(star(at - out * .012, out, .24, 9), "wound", "swell")
    glass = [[(lambda level=level: bubble(centre, half, level, .50), "swell")] for level in range(4)]
    bones = [q[0] for q in rig.bones]

    def far_hairs(base):                                                          # one stiff three-sided spike per bone; reduced hairs fell apart into splinters
        o = R.bars([(a, c) for _n, q in spikes for a, c in zip(q[:-1], q[1:])], .034, "Flesh", base, 0, False)
        p = np.concatenate([[q[0]] * 3 + [q[1]] * 3 + [q[1]] * 3 + [q[2]] * 3 for _n, q in spikes])
        c = R.lib.coords(o)
        size = np.tile(np.repeat([1.0, .8, .8, .12], 3), len(spikes))
        R.lib.set_coords(o, p + (c - p) * size[:, None])
        return o

    def far_weights(q):
        w = np.zeros((len(q), len(bones)))
        for k, (n, _q) in enumerate(spikes):
            w[k * 12:k * 12 + 12, bones.index(n)] = 1
        return w
    return R.finish("Burster", pieces, rig, 1024, .034, .10, .6, dict(flesh=(.42, .17, .115), hairs=(.55, .35, 0), fine=(.45, 0, 0), tuft=(.5, .3, 0), bristles=(.5, 0, 0), wound=(.45, .18, .10)), DRAFT, glass, extras=[[], [], [], [(far_hairs, far_weights)]],
                    after=dict(textures_metres=1.0, pods=True, daylight=True, hair_tips_cm=feet, head=dict(bone="swell", centre_cm=R.ue(centre), radii_cm=[round(float(q) * 100, 2) for q in half])))


def burster_shots(d):
    import math as m
    at = {b["name"]: np.array(b["at"]) * [.01, -.01, .01] for b in d["bones"]}
    wave = {n: ((0, 1, 0), 30 * m.sin(int(n[-2:]) * .9 + (n[6] == "r"))) for n in at if n.startswith("cilia")}
    big = lambda k: dict(world=dict(swell=(np.eye(3) * k, at["swell"] + V(0, 0, (k - 1) * .30))))
    R.show(d, [(0, {}, (0, 0, 0), None)], "Burster_rest.png", (-.1, 0, .6), 6.4, 28, -40, wide=1400, high=950)
    R.show(d, [(0, {}, (0, 0, 0), None)], "Burster_game.png", (0, 0, .5), 30, 56, -40, lens=54, wide=640, high=420, samples=64)
    if "--quick" in ARGS:
        return
    R.show(d, [(0, {}, (0, 0, 0), None)], "Burster_back.png", (-.1, 0, .6), 6.4, 30, 150, wide=1400, high=950)
    R.show(d, [(0, dict(wave, head=((0, 0, 1), 22), tail_01=((0, 0, 1), -25)), (0, -1.7, 0), None), (0, dict(wave, **big(1.22)), (0, 1.7, 0), None)], "Burster_moved.png", (0, 0, .6), 9.5, 32, 25, wide=1700, high=850)
    R.show(d, [(0, dict(body=((1, 0, 0), 180)), (0, 0, .7), None)], "Burster_belly.png", (0, 0, .7), 6.4, 40, 60, wide=1400, high=900)
    R.show(d, [(n, {}, (0, (n - 1.5) * 2.7, 0), None) for n in range(4)], "Burster_levels.png", (0, 0, .5), 14, 34, 20, wide=1900, high=800)


# ------------------------------------------------------------------------------------------------ the taken tank
HOSTS = R.OUT + "Hosts/"


class Host:
    """The T-34-85 as the game puts it together, from dump_hosts.py. Blender metres, in the space of the vehicle."""

    def __init__(self, name="T34"):
        path = HOSTS + name + ".json"
        self.parts = {p["name"]: p for p in json.load(open(path)) if p.get("points")}
        for p in self.parts.values():
            p["v"] = (np.array(p["points"]) * p["scale"] + p["at"]) * [.01, -.01, .01]
            p["f"] = np.array(p["faces"])[:, ::-1]
            a, b, c = (p["v"][p["f"][:, k]] for k in range(3))
            if (np.cross(b - a, c - a) * (a - p["v"].mean(0))).sum() < 0:         # the two sources wind their faces differently
                p["f"], p["uvs"] = p["f"][:, ::-1], p["uvs"] and [q[::-1] for q in p["uvs"]]
        self.at = {k: np.array(p["at"]) * [.01, -.01, .01] for k, p in self.parts.items()}
        self.trunnion = V(1.503, .0738, 2.03)                                     # bone B_Mantlet: the gun goes up and down round it
        print("HOST", path.split("/")[-1], {k: len(p["f"]) for k, p in self.parts.items()}, {k: q.round(3).tolist() for k, q in self.at.items()})

    def moved(self, name, yaw=0.0, pitch=0.0):
        """Points of a part with the turret turned and the gun raised, degrees."""
        q = self.parts[name]["v"]
        if name == "Turret":
            q = (q - self.trunnion) @ R.turn((0, 1, 0), -pitch).T + self.trunnion
        if name in ("Turret", "MainTurretMesh"):
            q = (q - self.at["Turret"]) @ R.turn((0, 0, 1), yaw).T + self.at["Turret"]
        return q

    def draw(self, yaw=0.0, pitch=0.0, offset=(0, 0, 0), only=None):
        paint = R.armour()
        dark = bpy.data.materials.new("HostTrack")
        dark.use_nodes = True
        dark.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value, dark.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = (.03, .028, .025, 1), .8
        for name, p in self.parts.items():
            if only and name not in only:
                continue
            o = R.lib.new_object("host_" + name, self.moved(name, yaw, pitch) + np.asarray(offset, float), p["f"])
            o.data.materials.append(paint if p["uvs"] else dark)
            if p["uvs"]:
                uv = np.array(p["uvs"])[:, ::-1].reshape(-1, 2) * [1, -1] + [0, 1]
                o.data.uv_layers.new(name="UVMap").data.foreach_set("uv", uv.astype(np.float32).ravel())
            o.data.use_auto_smooth, o.data.auto_smooth_angle = True, math.radians(35)
            for f in o.data.polygons:
                f.use_smooth = True


def host_look(_d):
    h = Host()
    nothing = dict(name="Host", slots=["Plain"], bones=[dict(name="root", parent="", at=[0.0, 0, 0])], daylight=True, lods=[dict(p=[[0, 0, -100.5], [1, 0, -100], [0, 1, -100]], n=[[0, 0, 1.0]] * 3, uv=[[0, 0]] * 3, w=[[[0, 1]]] * 3, t=[[0, 1, 2]], s=[0])])
    for name, yaw, pitch, far, at in (("top", 0, 89, 7, (.3, 0, 2)), ("left", 90, 20, 7, (.3, 0, 1.4)), ("right", -90, 20, 7, (.3, 0, 1.4)), ("front", 25, 35, 8, (.3, 0, 1.4)), ("rear", 205, 35, 8, (.3, 0, 1.4)), ("roof", 0, 89, 3.4, (.45, 0, 2.6))):
        R.show(nothing, [(0, {}, (0, 0, 0), None)], "Host_%s.png" % name, at, far, pitch, yaw, wide=1100, high=700, samples=16, also=h.draw)


def sound_charts(G):
    """Wraps the chart maker: charts that come out folded over or badly stretched are cut in two along their length and unfolded again."""
    plain = G["unwrap_charts"]

    def unwrap(obj, cone=64):
        plain(obj, cone)
        mesh = obj.data
        p = R.lib.coords(obj)
        index = np.array([t.vertices[:] for t in mesh.polygons])
        loops = np.array([t.loop_indices[:] for t in mesh.polygons])
        middle = p[index].mean(1)
        for turn in range(9):
            pairs = {}
            for f in mesh.polygons:
                for key in f.edge_keys:
                    pairs.setdefault(key, []).append(f.index)
            seam = {tuple(e.key) for e in mesh.edges if e.use_seam}
            up = list(range(len(index)))

            def find(i):
                while up[i] != i:
                    up[i] = i = up[up[i]]
                return i
            for key, fs in pairs.items():
                if len(fs) == 2 and key not in seam:
                    up[find(fs[0])] = find(fs[1])
            chart = np.array([find(i) for i in range(len(index))])
            uv = np.empty(len(mesh.loops) * 2, np.float32)
            mesh.uv_layers[0].data.foreach_get("uv", uv)
            uv = uv.reshape(-1, 2)[loops].astype(float)
            a, b = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
            flat = a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]
            solid = np.linalg.norm(np.cross(p[index[:, 1]] - p[index[:, 0]], p[index[:, 2]] - p[index[:, 0]]), axis=1)
            bad = []
            for c in np.unique(chart):
                k = np.nonzero(chart == c)[0]
                if len(k) < 6:
                    continue
                scale = np.abs(flat[k]) / np.maximum(solid[k], 1e-12)
                order = np.argsort(scale)
                heavy = np.cumsum(solid[k][order]) / solid[k].sum()
                low, high = (scale[order][min(len(k) - 1, np.searchsorted(heavy, q))] for q in (.05, .95))
                if min((flat[k] < 0).mean(), (flat[k] > 0).mean()) > .03 or high > 12 * max(low, 1e-12):      # areas: 12 is about 3.5 in length
                    bad.append(k)
            print("PARTS charts %d, bad %d" % (len(np.unique(chart)), len(bad)))
            if not bad:
                break
            half = np.zeros(len(index), int)
            for k in bad:
                q = middle[k] - middle[k].mean(0)
                along = q @ np.linalg.svd(q, full_matrices=False)[2][0]
                half[k] = 1 + (along > np.median(along))
            for e in mesh.edges:
                fs = pairs.get(tuple(e.key), ())
                if len(fs) == 2 and half[fs[0]] != half[fs[1]] and chart[fs[0]] == chart[fs[1]]:
                    e.use_seam = True
            R.lib.only(obj)
            bpy.ops.object.mode_set(mode="EDIT")
            bpy.ops.mesh.select_all(action="SELECT")
            bpy.ops.uv.unwrap(method="ANGLE_BASED", fill_holes=True, margin=.001)
            bpy.ops.object.mode_set(mode="OBJECT")
    G["unwrap_charts"] = unwrap


class Armour:
    """One mesh of the tank in its own space, to lay growth on."""

    def __init__(self, host, name):
        from mathutils.bvhtree import BVHTree
        p = host.parts[name]
        self.at, self.v = host.at[name], p["v"] - host.at[name]
        self.f, self.uv = p["f"], np.array(p["uvs"])[:, ::-1]
        a, b, c = (self.v[self.f[:, k]] for k in range(3))
        self.n = np.cross(b - a, c - a)
        self.n /= np.maximum(np.linalg.norm(self.n, axis=1), 1e-9)[:, None]
        self.tree = BVHTree.FromPolygons(self.v.tolist(), self.f.tolist())

    def touch(self, p):
        q, n, _i, _d = self.tree.find_nearest([float(x) for x in p])
        return V(*q), V(*n)

    def drop(self, p, way=(0, 0, -1)):
        q, n, _i, _d = self.tree.ray_cast([float(x) for x in p], [float(x) for x in way])
        assert q is not None, ("nothing below", tuple(p))
        return V(*q), V(*n)

    def paint(self, p):
        """Texture place of the armour under a point."""
        q, _n, i, _d = self.tree.find_nearest([float(x) for x in p])
        a, b, c = self.v[self.f[i]]
        u, v, w = b - a, c - a, V(*q) - a
        uu, uv, vv, wu, wv = u @ u, u @ v, v @ v, w @ u, w @ v
        d = uu * vv - uv * uv
        s, t = (vv * wu - uv * wv) / d, (uu * wv - uv * wu) / d
        return self.uv[i][0] * (1 - s - t) + self.uv[i][1] * s + self.uv[i][2] * t

    def depth(self, c):
        out = np.empty(len(c))
        for k, p in enumerate(c.tolist()):
            q, n, _i, _d = self.tree.find_nearest(p)
            out[k] = -((p[0] - q[0]) * n[0] + (p[1] - q[1]) * n[1] + (p[2] - q[2]) * n[2])
        return out

    def drape(self, points, step=.045, lift=0.0):
        """A path that follows the armour. lift: height over it, a number or a list that goes with the points."""
        path, high, long = R.G["spread"](points, np.broadcast_to(np.asarray(lift, float), len(points)), 60)
        count = max(5, int(long / step))
        path, high, _l = R.G["spread"](points, np.broadcast_to(np.asarray(lift, float), len(points)), count)
        got = [self.touch(q) for q in path]
        p, n = np.array([g[0] for g in got]), np.array([g[1] for g in got])
        for _ in range(3):
            n[1:-1] = n[1:-1] + .5 * (n[:-2] + n[2:])
            n /= np.linalg.norm(n, axis=1)[:, None]
        q = p + n * high[:, None]
        for _ in range(2):
            q[1:-1] = .5 * q[1:-1] + .25 * (q[:-2] + q[2:])
        return q, n


class Growth:
    """What the two pieces on the tank have in common: skin on the armour, plates that break through it, small phages, and the parts that are added after the baking."""

    def __init__(self, name, part, box, voxel, seed):
        self.G = R.start(name, ["Flesh", "Plate", "Bone", "Glass", "Vein", "Armour"])
        sound_charts(self.G)
        self.name, self.host = name, Host()
        self.arm = Armour(self.host, part)
        self.b = self.G["RealBody"](*box, voxel, seed)
        self.rng = np.random.default_rng(seed)
        self.pieces, self.petals, self.cords, self.planes, self.glass = [], [], [], [], [[], [], [], []]

    def add(self, piece, part, weights="root"):
        piece.part = part
        self.pieces.append(R.weigh(piece, weights))

    def vein(self, points, radii, lift=.0, k=.05, vess=.35):
        """A tendril of flesh over the armour."""
        path, _n = self.arm.drape(points, .06, lift)
        _p, r, _l = self.G["spread"](points, radii, len(path))
        beat = 1 + .16 * np.sin(np.arange(len(path)) * 1.15 + self.rng.uniform(0, 6))
        self.b.tube(path, r * beat, k=k, vess=vess)
        return path

    def plate(self, at, run, long, wide, seed, lift=.10, thick=.095, round_=.80, flap=True):
        """A scale of volcanic glass that has pushed up through the armour. at: near its middle; run: from the raised lip to the end that stays under the skin."""
        p, n = self.arm.touch(at)
        ends = [self.arm.touch(p + unit(V(*run) - n * (V(*run) @ n)) * long * s) for s in (-.42, 0, .42)]
        n = unit(sum(e[1] for e in ends) + n)
        d = unit(V(*run) - n * (V(*run) @ n))
        side = np.cross(d, n)
        a, b = p - d * long / 2 + n * lift, p + d * long / 2 + n * .012
        self.add(shield((a - n * round_, b - n * round_), n, (round_, round_), math.degrees(wide / 2 / round_), thick, seed, slim=.22), "plates")
        for s in (-1, 1):                                                         # the skin that comes up with it: a lip on both sides and under the raised end
            edge = [p + d * long * t + side * s * wide * w + n * h for t, w, h in ((-.50, .40, lift * .30), (-.2, .50, .0), (.15, .53, -.01), (.55, .42, -.01))]
            self.b.tube(edge, [.040, .046, .044, .036], k=.04, vess=.45)
        under = [p - d * long * .47 + side * wide * w + n * lift * h for w, h in ((-.38, .05), (0, .25), (.38, .05))]
        self.b.tube(under, [.055, .070, .055], k=.05, vess=.3)
        if flap:
            self.torn(p, n, d, side, long, wide, seed)

    def torn(self, p, n, d, side, long, wide, seed, count=10, share=.78, high=.17):
        """Tongues of the armour itself, bent up round the hole."""
        rng = np.random.default_rng(seed + 300)
        for k in range(count):
            if rng.random() > share:
                continue
            a = (k + rng.uniform(-.25, .25)) / count * math.tau
            e = d * math.cos(a) * long * .5 + side * math.sin(a) * wide * .5
            o = unit(e)
            t = unit(np.cross(n, o))
            hinge, up = self.arm.touch(p + e + o * .095)
            if up @ n < .8 or np.linalg.norm(hinge - p - e - o * .095) > .11:                                                       # the hinge lies on another face of the tank
                continue
            tall, broad = high * rng.uniform(.7, 1.25), rng.uniform(.08, .14)
            lean = rng.uniform(.0, .35)
            self.petals.append((hinge - n * .008, o, t, n, tall, broad, lean, rng.uniform(-.5, .5)))

    def coil(self, at, n, radius, thick, turns, seed, rise=.05):
        """Red glass wound up in an open hatch."""
        side = unit(np.cross(n, V(1, .2, 0)))
        other = np.cross(n, side)
        s = np.linspace(0, 1, int(turns * 34))
        a = s * turns * math.tau + seed
        r = radius * (1 - s) ** .85 * (1 + .06 * np.sin(5 * a / 3 + seed))
        path = np.asarray(at, float) + side * (np.cos(a) * r)[:, None] + other * (np.sin(a) * r)[:, None] + n * (rise * np.sin(s * math.pi / 2) + .012 * np.sin(a * 1.7))[:, None]
        path[0] = path[0] - n * thick
        self.cords.append((path, thick, .07))

    def cord(self, points, thick, lift=None):
        """A line of red glass over the armour; both ends go down into skin."""
        lift = thick * .8 if lift is None else lift
        path, n = self.arm.drape(points, .03, lift)
        x = np.linspace(0, 1, len(path))
        sway = np.sin(x * len(path) * .03 / .16 * math.tau + self.rng.uniform(0, 6)) * thick * .35
        path = path + np.cross(np.gradient(path, axis=0) / .03, n) * sway[:, None]
        for k in (0, -1):
            path[k] = path[k] - n[k] * thick * 1.6
        self.cords.append((path, thick, .0))

    def phage(self, foot, up, size, toes, glass=True, legs=(0, 1, 2, 3, 4, 5), seed=1, tall=1.0):
        """A small or big phage that has bitten into the armour at foot. toes: where its six claws hold. Returns the places of its neck and the middle of its head."""
        G, b, rng, lib = self.G, self.b, np.random.default_rng(seed), R.lib
        foot, up = V(*foot), unit(up)
        side = unit(np.cross(V(0, 1, 0), up))
        other = np.cross(up, side)
        spin = np.stack([side, other, up], 1)
        P = lambda z, r=0.0, a=0.0: foot + (up * z * tall + (side * math.cos(a) + other * math.sin(a)) * r) * size
        thin = lambda r: max(r * size, .021)
        b.ellipsoid(foot, (.36 * size, .36 * size, .13 * size + .02), k=.10)
        z = np.linspace(.24, .92, 37)
        b.tube([P(q) for q in z], [(.178 + .034 * math.cos(q / .097 * math.tau)) * size for q in z], k=.012, vess=.0)      # the ringed sheath
        b.tube([P(.90), P(.98)], [.19 * size, .25 * size], k=.03)
        ring = G["tube"]("Bone", [P(.08), P(.17), P(.27), P(.36)], [.20 * size, .37 * size, .35 * size, .15 * size], 8, 9, G["horn_relief"](.1, seed), order=(.3, .4))
        self.add(ring, "bones")
        neck = G["tube"]("Bone", [P(.84), P(.90), P(.98), P(1.02)], [.15 * size, .275 * size, .265 * size, .16 * size], 7, 9, G["horn_relief"](.1, seed + 1), order=(.3, .4))
        self.add(neck, "bones", "head" if glass else "root")
        half = V(.46, .46, .56) * size
        centre = P(0) + up * (.96 * tall * size + half[2] * .97)
        v, f, e, normals, _off = G["icosahedron"](V(0, 0, 0), half)
        v, normals = v @ spin.T + centre, normals @ spin.T
        edges = [(centre + spin @ i, centre + spin @ j) for i, j in e]
        if not glass:
            b.ellipsoid(centre, half * .80, k=.04)
        for i, j in edges:
            path, r, _l = G["spread"]([i, (i + j) / 2 * .985 + centre * .015, j], [thin(.056), thin(.030), thin(.056)], 9)
            b.tube(path, r, k=.03, vess=.5)
        if glass:
            self.planes.append((normals, (normals * v[f[:, 0]]).sum(1)))
            self.edges = edges

            def shell(level):
                o = glass_level(V(0, 0, 0), half * 2 / size * .5 * (1 if level < 2 else .985), level, .034)
                lib.set_coords(o, lib.coords(o) * size @ spin.T + centre)
                return o
            for level in range(4):
                self.glass[level].append((lambda level=level: shell(level), "head"))
            self.head = dict(bone="head", centre_cm=R.ue(centre), radii_cm=[round(float(q) * 100, 2) for q in half])
        for i in legs:
            toe, n = self.arm.touch(toes[i])
            a = toe - foot
            a = unit(a - up * (a @ up))
            hip, ankle = P(.27) + a * .27 * size, toe + n * .11 * size
            knee = hip + (toe - hip) * .46 + a * .20 * size
            knee += up * ((.93 + .10 * rng.uniform(-1, 1)) * size - (knee - foot) @ up)
            for points, radii in (([hip - a * .12 * size, (hip + knee) / 2 + up * .07 * size, knee], (.090, .064, .060)), ([knee, (knee + ankle) / 2 + a * .05 * size, ankle], (.060, .050, .046))):
                path, r, _l = G["spread"](points, [thin(q) for q in radii], 9)
                b.tube(path, r, k=.04, vess=.25)
            b.ellipsoid(knee, (max(.092 * size, .034),) * 3, k=.03)
            b.ellipsoid(toe + n * .02, (max(.085 * size, .036),) * 3, k=.04)
            down = unit(toe - knee)
            ahead = unit(a - n * (a @ n) + 1e-6)
            across = np.cross(n, ahead)
            for c in (-1, 0, 1):
                w = unit(ahead * math.cos(c * .75) + across * math.sin(c * .75))
                s0 = ankle - n * .02 * size
                self.add(G["tube"]("Bone", [s0 - w * .03 * size, s0 + w * .13 * size + n * .03 * size, s0 + w * .27 * size - n * .13 * size], [max(.048 * size, .02), max(.036 * size, .014), .004], 5, 5,
                                   G["horn_relief"](.2, seed + c + 7 * i), order=(.6, 1)), "claws")
        return P(.90), centre

    def finish(self, tris, rig, weights, shares, seed, order, soft=lambda p: np.where(p[:, 2] > 1.2, .7, .8), split=None):
        def keep(c):
            d = self.arm.depth(c)
            seen = ~((d > .022) & (d < .35) & (c[:, 0] > -3.02))                 # behind the tank nothing is hidden by it
            for planes in self.planes:
                seen &= self.G["inside_depth"](c, planes) < .012
            return seen
        self.b.mould(.010, self.G["Noise"](seed, 3.0))
        flesh = self.G["flesh_body"](self.b, tris, .24, seed, order, keep=keep, soft=soft, rope=(.055, .012))
        self.add(flesh, "flesh", weights(R.lib.coords(flesh.low)))
        self.pieces.insert(0, self.pieces.pop())
        if self.planes:
            place = len({q.part for q in self.pieces})
            size = np.mean([np.linalg.norm(i - j) for i, j in self.edges])
            for level, radius in ((2, .088), (3, .100)):
                self.glass[level].append(((lambda base, radius=radius: R.bars(self.edges, radius * size, "Flesh", base, place, level < 3)), "head", True))
        record = R.finish(self.name, self.pieces, rig, 2048, .036, .12, .8, shares, DRAFT, self.glass if self.planes else (), cone=52, pane_slots=["Glass"], split=split,
                          after=dict(textures_metres=1.4, daylight=True, **(dict(head=self.head) if self.planes else {})))
        return self.dress(record)

    def dress(self, record):
        """Adds the red glass and the torn armour, which keep texture places of their own. Slots are sorted again."""
        slots, base_radius = record["slots"], float(np.mean([t for _p, t, _o in self.cords]))
        record["line_radius_cm"] = round(base_radius * 100, 2)
        counts = []
        for level, lod in enumerate(record["lods"]):
            before = len(lod["t"])
            sides, step = ((6, .055), (5, .09), (4, .15), (3, .24))[level]

            def put(p, n, uv, faces, slot, far):
                base = len(lod["p"])
                a, b, c = (p[faces[:, k]] for k in range(3))
                wrong = (np.cross(b - a, c - a) * n[faces].mean(1)).sum(1) < 0
                faces = np.where(wrong[:, None], faces[:, ::-1], faces)
                lod["p"] += np.round(p * [100, -100, 100], 4).tolist()
                lod["n"] += np.round(n * [1, -1, 1], 5).tolist()
                lod["uv"] += np.round(uv, 6).tolist()
                lod["c"] += [[0, 0, 1, round(float(k), 4)] for k in np.broadcast_to(far, len(p))]
                lod["w"] += [[[0, 1.0]]] * len(p)
                lod["t"] += (faces + base).tolist()
                lod["s"] += [slots.index(slot)] * len(faces)
            for path, thick, tight in self.cords:
                run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
                count = max(4, int(run[-1] / (step if not tight else max(tight * .8, step * .75))) + 1)
                s = np.linspace(0, run[-1], count)
                c = np.stack([np.interp(s, run, path[:, k]) for k in range(3)], -1)
                near = np.clip(np.minimum(s, run[-1] - s) / .07, 0, 1)
                r = thick * (.30 + .70 * near) * (1 + .07 * np.sin(s * 23 + thick * 900))
                way = np.gradient(c, axis=0)
                way /= np.linalg.norm(way, axis=1)[:, None]
                side = np.zeros_like(c)
                now = np.cross(way[0], [0, 0, 1.0] if abs(way[0][2]) < .9 else [1.0, 0, 0])
                for k in range(count):
                    now = now - way[k] * (now @ way[k])
                    now = side[k] = unit(now)
                top = np.cross(way, side)
                u = np.linspace(0, 1, sides + 1)
                normal = (np.cos(u * math.tau)[None, :, None] * side[:, None] + np.sin(u * math.tau)[None, :, None] * top[:, None]).reshape(-1, 3)
                p = np.repeat(c, sides + 1, 0) + normal * np.repeat(r, sides + 1)[:, None]
                i, k = (z.ravel() for z in np.meshgrid(np.arange(count - 1), np.arange(sides), indexing="ij"))
                one = np.stack([i * (sides + 1) + k, (i + 1) * (sides + 1) + k, (i + 1) * (sides + 1) + k + 1], -1)
                two = np.stack([i * (sides + 1) + k, (i + 1) * (sides + 1) + k + 1, i * (sides + 1) + k + 1], -1)
                # the look counts lengths in LineRadius; a line of another thickness gets its length scaled to match
                put(p, normal, np.stack([np.tile(u, count), np.repeat(s * base_radius / thick, sides + 1)], -1), np.concatenate([one, two]), "Vein", .4)
            for hinge, o, t, n, tall, broad, lean, bias in self.petals if level < 2 else ():
                rows = [(0, 0, 1.0, 0), (.45, .10, .86, .2), (.80, .30, .50, .6), (1.0, .55, .06, 1.0)] if level == 0 else [(0, 0, 1.0, 0), (1.0, .4, .08, 1.0)]
                front, back, uv = [], [], []
                for h, w, half, shift in rows:
                    middle = hinge + n * h * tall + o * (w * lean * tall)
                    for s in (-1, 1):
                        q = middle + t * broad * (s * half + shift * bias)
                        front.append(q - o * .007), back.append(q + o * .007)
                        uv.append(self.arm.paint(hinge - o * h * tall + t * broad * s * half))
                m, uv = len(rows), np.array(uv)
                quads = [(2 * k, 2 * k + 1, 2 * k + 3, 2 * k + 2) for k in range(m - 1)]
                for sheet, way in ((front, -1), (back, 1)):
                    q = np.array(sheet)
                    face = np.array([x for a, b, c, d in quads for x in ((a, b, c), (a, c, d))])
                    slope = np.array([unit(o * way + n * (.0 if way > 0 else .25)) for _ in q])
                    put(q, slope, uv, face, "Armour", .2)
                f, k = np.array(front), np.array(back)
                rim = [2 * j for j in range(m)] + [2 * j + 1 for j in reversed(range(m))]
                for a, b in zip(rim[:-1], rim[1:]):
                    q = np.array([f[a], f[b], k[b], k[a]])
                    out = unit((q.mean(0) - (hinge + n * tall * .4)) + 1e-6)
                    put(q, np.repeat(out[None], 4, 0), uv[[a, b, b, a]], np.array([(0, 1, 2), (0, 2, 3)]), "Armour", .2)
            order = np.argsort(lod["s"], kind="stable")
            lod["t"], lod["s"] = [lod["t"][k] for k in order], [lod["s"][k] for k in order]
            counts.append(len(lod["t"]) - before)
            if self.name == "HuskTank_Hull":                                      # nothing hangs from the fenders into the track, which moves on its springs
                p = np.array(lod["p"])
                floor = np.interp(p[:, 0], (-306, -300, 265, 275, 285), (0, 106, 106, 103, 98)) * ((abs(p[:, 1]) > 93) & (p[:, 0] > -306))
                p[:, 2] = np.maximum(p[:, 2], floor)
                y = p[:, 1] - 2                                                   # in the vehicle; the track begins 94.9 cm from the middle and its links are sprung
                beside = (abs(y) > 86) & (floor == 0) & (p[:, 2] < 106) & (p[:, 0] > -312) & (p[:, 0] < 296)
                p[:, 1] = np.where(beside, np.sign(y) * 80 + 2, p[:, 1])
                lod["p"] = np.round(p, 4).tolist()
        json.dump(record, open(R.MESHES + record["name"] + ".json", "w"))
        for k, s in enumerate(slots):
            print("PARTS", s, [sum(1 for q in lod["s"] if q == k) for lod in record["lods"]])
        print("BUILT with red glass and torn armour %s: triangles %s, of these added %s; line radius %.1f cm, torn pieces %d" % (record["name"], [len(q["t"]) for q in record["lods"]], counts, record["line_radius_cm"], len(self.petals)), flush=True)
        return record


def husk_turret():
    """The big phage on the roof of the T-34-85's turret. Space: component MainTurretMesh of the turret actor. The number on the left cheek and the star on the right one stay bare."""
    g = Growth("HuskTank_Turret", "MainTurretMesh", ((-1.75, -1.40, .12), (1.30, 1.40, 3.10)), .0165, 21)
    b, arm, rng = g.b, g.arm, g.rng
    foot = arm.drop((-.26, -.24, 2))[0]
    toes = [(.74, .50, .84), (-.34, .96, .62), (-1.12, .62, .70), (-1.24, -.40, .74), (-.42, -.96, .62), (.70, -.56, .84)]
    neck, centre = g.phage(foot, (0, 0, 1), 1.0, toes, seed=3)
    rig = R.Rig()
    rig.add("body", "root", foot + V(0, 0, .36))
    rig.add("head", "body", neck)
    cup = V(-.35, .36, 1.055)                                                     # the commander's cupola, burst open
    for i in range(12):
        a = i / 12 * math.tau
        e = V(math.cos(a), math.sin(a), 0)
        if i % 4 != 1:
            b.ellipsoid(cup + e * .36 + V(0, 0, .015), (.085, .085, .055), k=.05)
        g.petals.append((cup + e * .385 - V(0, 0, .015), e, unit(np.cross(V(0, 0, 1), e)), V(0, 0, 1), .10 + .05 * rng.uniform(0, 1), .075, .8, rng.uniform(-.4, .4)))
    g.coil(cup + V(0, 0, .060), V(0, 0, 1), .30, .058, 2.6, 1.0, rise=.17)
    g.coil(V(-.95, -.25, .955), V(0, 0, 1), .20, .042, 2.2, 2.0, rise=.13)        # and where the rear vent was
    for i in range(9):
        a = i / 9 * math.tau
        b.ellipsoid(V(-.95 + .245 * math.cos(a), -.25 + .245 * math.sin(a), .91), (.075, .075, .05), k=.05)
    # skin that spreads from the foot over the roof and hangs down the walls
    b.ellipsoid(foot - V(0, 0, .02), (.52, .48, .07), k=.12)
    b.ellipsoid(V(-.72, .02, .90), (.40, .34, .05), k=.12)
    for pts, r in (([foot, (-.70, -.10, .9), (-1.05, .10, .88), (-1.32, .22, .72), (-1.38, .25, .48)], (.13, .11, .10, .085, .035)),
                   ([foot, (-.62, -.52, .9), (-.80, -.80, .62), (-.86, -.90, .42)], (.12, .10, .085, .03)),
                   ([foot, (-.08, -.50, .9), (-.10, -.78, .82), (-.14, -.94, .56), (-.16, -1.0, .42)], (.12, .09, .08, .065, .025)),
                   ([foot, (.06, .05, .9), (.30, .28, .9), (.56, .36, .88), (.72, .30, .86)], (.12, .08, .062, .05, .02)),
                   ([foot, (.02, -.02, .9), (.42, .02, .9), (.66, -.12, .88)], (.11, .07, .05, .02)),
                   ([cup, (-.60, .72, .86), (-.70, .86, .55), (-.74, .92, .42)], (.10, .09, .07, .025)),
                   ([cup, (-.90, .50, .88), (-1.16, .52, .72), (-1.28, .46, .46)], (.10, .085, .07, .03)),
                   ([(-.95, -.25, .92), (-1.24, -.18, .84), (-1.36, -.12, .55), (-1.38, -.10, .42)], (.10, .08, .07, .03)),
                   ([(-1.05, -.45, .9), (-1.22, -.52, .68), (-1.26, -.56, .44)], (.09, .07, .03))):
        g.vein(pts, r)
    # black glass through roof edge, rear corners and rear wall; every next scale lies under the lip of the one before
    down = (0, 0, -1)
    for n, (at, run, long, wide, lift) in enumerate((((-.58, -.88, .70), (-.35, 0, -1), .52, .50, .15), ((-1.02, -.74, .68), (-.2, 0, -1), .52, .48, .16),
                                                     ((-1.00, .76, .68), (-.2, 0, -1), .52, .50, .16), ((-.56, .90, .66), (-.25, 0, -1), .46, .42, .13),
                                                     ((-1.33, .36, .68), down, .52, .46, .16), ((-1.33, -.36, .68), down, .50, .46, .15), ((-1.36, .0, .64), down, .46, .38, .21),
                                                     ((.50, -.44, .90), (.75, -.5, 0), .48, .40, .14), ((.36, .34, .90), (1, .05, 0), .42, .34, .12))):
        g.plate(at, run, long, wide, 40 + n, lift=lift)
    # red glass runs from the hatches
    for pts, t in (([cup + V(-.20, .20, .05), (-.52, .70, .9), (-.44, .90, .62), (-.46, .98, .42)], .034), ([cup + V(.22, .10, .05), (.05, .30, .9), (.30, .26, .9), (.52, .14, .88)], .030),
                   ([cup + V(-.24, -.05, .05), (-.78, .22, .9), (-1.12, .24, .87), (-1.32, .14, .72), (-1.37, .16, .42)], .036), ([(-.95, -.25, .95), (-1.16, -.32, .86), (-1.34, -.16, .62), (-1.38, -.17, .42)], .034),
                   ([(-.95, -.25, .95), (-.84, -.58, .88), (-.82, -.84, .62), (-.78, -.92, .42)], .032), ([foot + V(.30, -.05, .06), (.06, -.52, .9), (-.02, -.76, .82), (-.04, -.94, .56), (-.06, -1.0, .42)], .030),
                   ([foot + V(.30, .10, .06), (.30, .10, .9), (.58, .06, .89), (.74, .18, .85)], .026)):
        g.cord([V(*p) for p in pts], t)

    def weights(q):
        z = q[:, 2] - foot[2]
        near = (((z > 1.02) & (np.hypot(q[:, 0] - foot[0], q[:, 1] - foot[1]) < .57)) | (np.hypot(q[:, 0] - foot[0], q[:, 1] - foot[1]) < .25)) * 1.0
        low, high = smooth(.34, .56, z) * near, smooth(.62, .92, z) * near        # only the sheath and what it carries; the legs stand still on the armour
        return dict(root=1 - low, body=low * (1 - high), head=low * high)
    return g.finish(6800, rig, weights, dict(flesh=(.45, .21, .10), ribs=(.45, 0, 0), plates=(.45, .22, .11), bones=(.5, .26, .14), claws=(.5, .3, 0)), 23,
                    lambda p: np.clip(np.linalg.norm(p - foot, axis=1) / 1.8, 0, 1), split=("flesh", "ribs", lambda c: c[:, 2] > neck[2] + .10))


def husk_hull():
    """Growth on the hull of the T-34. Space: component Hull of the vehicle. All of it stays under the sweep of the gun and above the fenders; the right front side stays bare."""
    g = Growth("HuskTank_Hull", "Hull", ((-4.95, -1.55, -.06), (3.05, 1.62, 2.02)), .0215, 31)
    R.corners.pane = .2
    b, arm, rng = g.b, g.arm, g.rng
    foot = arm.touch((-2.96, .0, 1.00))[0]
    toes = [(-2.52, .30, 1.36), (-2.80, .62, 1.06), (-3.04, .56, .78), (-3.04, -.56, .78), (-2.80, -.62, 1.06), (-2.52, -.30, 1.36)]
    neck, centre = g.phage(foot, (-.85, 0, .53), .50, toes, seed=5, tall=.80)
    front = arm.touch((2.52, .06, .95))[0]
    g.phage(front, (.66, .10, .72), .40, [(2.24, .42, 1.1), (2.50, .56, .95), (2.76, .34, .8), (2.76, -.24, .8), (2.52, -.40, .95), (2.26, -.26, 1.1)], glass=False, seed=6)
    rig = R.Rig()
    rig.add("body", "root", foot + unit(V(-.85, 0, .53)) * .14)
    rig.add("head", "body", neck)
    for k, at in enumerate(((-3.02, 0, .70), (-3.45, 0, .36), (-4.0, 0, .13)), 1):
        rig.add("tail_%02d" % k, "body" if k == 1 else "tail_%02d" % (k - 1), at)
    # roots that the tank drags behind it, from its back plate between the tracks
    for i, y in enumerate((-.72, -.36, .02, .40, .74)):
        far, bend_ = 1.20 + .28 * math.sin(i * 2.3 + 1), (.10, -.07, .08, -.09, .06)[i]
        pts = [(-2.90, y * .96, .84 - .10 * (i % 2)), (-3.10, y, .62), (-3.38, y * 1.03 + bend_ * .5, .30), (-3.75, y * 1.08 + bend_, .10), (-3.35 - far * .72, y * 1.14 - bend_, .07), (-3.35 - far, y * 1.22 + bend_, .035)]
        path, r, _l = g.G["spread"](pts, [.135, .125, .105, .085, .060, .022], 34)
        path[:, 2] = np.maximum(path[:, 2], r * .75)
        b.tube(path, r * (1 + .14 * np.sin(np.arange(34) * 1.0 + i)), k=.03, vess=.4)
        b.ellipsoid(V(*pts[0]), (.15, .17, .15), k=.10)
    hatch, n = arm.drop((1.93, .27, 3))
    lid = unit(n + V(.25, 0, .3))
    side = V(0, 1, 0)
    ahead = np.cross(side, lid)
    for i in range(11):                                                           # the driver's hatch
        a = i / 11 * math.tau
        e = ahead * math.cos(a) * .27 + side * math.sin(a) * .26
        q, _n = arm.touch(hatch + e)
        if i % 5 != 2:
            b.ellipsoid(q, (.085, .085, .065), k=.05)
        g.petals.append((q + unit(e) * .07 - lid * .01, unit(e), unit(np.cross(lid, e)), lid, .08 + .06 * rng.uniform(0, 1), .07, .8, rng.uniform(-.4, .4)))
    b.ellipsoid(hatch, (.24, .24, .09), k=.05)
    g.coil(hatch + lid * .075, lid, .21, .046, 2.4, 0.5, rise=.09)
    round_, out_ = arm.drop((-2.64, 0, 3))                                         # the round hatch over the gearbox, above the small phage
    g.coil(round_ + out_ * .05, out_, .20, .044, 2.3, 1.5, rise=.09)
    for i in range(9):
        a = i / 9 * math.tau
        b.ellipsoid(arm.touch(round_ + V(math.cos(a) * .24, math.sin(a) * .26, 0))[0], (.08, .08, .055), k=.05)
    # skin
    for pts, r in (([hatch, (2.0, .62, 1.24), (1.72, .92, 1.34), (1.30, 1.06, 1.42), (.60, 1.14, 1.36), (-.20, 1.16, 1.34), (-1.0, 1.10, 1.38), (-1.75, .92, 1.52), (-2.25, .60, 1.52), foot], (.12, .11, .11, .10, .10, .10, .09, .085, .10, .10)),
                   ([hatch, (2.18, .34, 1.12), (2.42, .24, .98), front], (.11, .08, .07, .07)), ([hatch, (2.2, .70, 1.10), (2.5, .84, .92), (2.72, 1.05, 1.09), (2.84, 1.20, 1.03)], (.11, .09, .08, .07, .025)),
                   ([(1.3, 1.06, 1.42), (1.15, 1.26, 1.18), (1.0, 1.42, 1.30)], (.09, .07, .025)), ([(.05, 1.16, 1.34), (.12, 1.32, 1.12), (.30, 1.46, 1.10)], (.09, .07, .02)),
                   ([(-.75, 1.14, 1.36), (-.85, 1.32, 1.12), (-1.05, 1.47, 1.10)], (.09, .07, .02)), ([foot, (-2.52, -.40, 1.36), (-2.30, -.86, 1.46), (-1.95, -1.02, 1.42), (-1.62, -1.02, 1.42)], (.11, .10, .09, .07, .025)),
                   ([foot, (-2.36, .10, 1.52), (-2.05, .05, 1.64), (-1.60, .22, 1.66)], (.11, .09, .06, .02)), ([foot, (-2.86, .26, 1.05), (-3.02, .40, .82)], (.11, .10, .12)), ([foot, (-2.88, -.22, 1.05), (-3.02, -.36, .82)], (.11, .10, .12)),
                   ([(-2.6, .8, 1.25), (-2.78, 1.05, 1.13), (-2.95, 1.25, 1.06)], (.09, .07, .02)), ([(-2.5, -.8, 1.30), (-2.72, -1.05, 1.14), (-2.9, -1.3, 1.06)], (.08, .06, .02))):
        g.vein(pts, r)
    # black glass: a row of scales along the left side, two on the left front corner, a pair on the rear corners
    for n, (at, run, long, wide, lift) in enumerate((((2.02, .82, 1.18), (-.72, .32, 0), .62, .50, .16), ((2.42, .68, .98), (-.8, .15, 0), .50, .40, .14),
                                                     ((.86, 1.20, 1.26), (-1, 0, 0), .68, .44, .16), ((.34, 1.20, 1.28), (-1, 0, 0), .70, .48, .17), ((-.18, 1.20, 1.28), (-1, 0, 0), .70, .48, .17), ((-.70, 1.20, 1.28), (-1, 0, 0), .66, .46, .16),
                                                     ((-1.16, 1.18, 1.28), (-1, 0, 0), .52, .36, .12),
                                                     ((-2.50, .74, 1.34), (-.8, .15, -.5), .62, .50, .17), ((-2.52, -.76, 1.34), (-.8, -.15, -.5), .60, .48, .17), ((-2.16, .18, 1.62), (-1, .1, -.2), .40, .36, .11))):
        g.plate(at, run, long, wide, 60 + n, lift=lift)
    for pts, t in (([hatch + lid * .08, (2.02, .06, 1.24), (2.24, -.06, 1.12), (2.44, -.02, .98)], .026), ([hatch + lid * .08, (2.06, .48, 1.20), (2.28, .50, 1.08), (2.56, .56, .90), (2.72, .74, .80)], .030),
                   ([hatch + lid * .08, (1.70, .62, 1.44), (1.52, .90, 1.44), (1.18, 1.06, 1.42), (.62, 1.04, 1.46), (.10, 1.03, 1.46)], .034), ([(.10, 1.03, 1.46), (-.60, 1.04, 1.46), (-1.30, 1.00, 1.46), (-1.85, .90, 1.54), (-2.30, .42, 1.50), round_], .034),
                   ([round_ + V(0, .1, .06), (-2.40, .24, 1.46), (-2.16, .26, 1.60), (-1.62, .56, 1.66), (-1.30, .82, 1.62)], .026), ([round_ + V(0, -.1, .06), (-2.44, -.30, 1.44), (-2.26, -.60, 1.53), (-1.90, -.88, 1.55)], .028),
                   ([round_ + out_ * .06, (-2.80, .16, 1.16), (-3.0, .24, .90), (-3.05, .20, .70)], .034), ([round_ + out_ * .06, (-2.80, -.20, 1.16), (-2.98, -.30, .92), (-3.05, -.36, .70)], .034)):
        g.cord([V(*p) for p in pts], t)
    out = unit(V(-.85, 0, .53))

    def weights(q):
        along = (q - foot) @ out
        off = np.linalg.norm(q - foot - along[:, None] * out, axis=1)
        mine = (off < np.where(along > .40, .30, .125)) & (along > .10)
        low, high = smooth(.12, .22, along) * mine, smooth(.24, .36, along) * mine
        x = q[:, 0]
        drag = (1 - np.maximum(low, high)) * (q[:, 2] < .80)
        a, m, z = smooth(-3.02, -3.24, x) * drag, smooth(-3.30, -3.60, x) * drag, smooth(-3.80, -4.15, x) * drag
        return dict(root=np.clip(1 - low - a, 0, 1), body=low * (1 - high), head=low * high, tail_01=a - m, tail_02=m - z, tail_03=z)
    return g.finish(8200, rig, weights, dict(flesh=(.45, .20, .09), ribs=(.45, 0, 0), plates=(.45, .22, .11), bones=(.5, .26, 0), claws=(.5, .25, 0)), 33, lambda p: np.clip(1 - (p[:, 0] + 4.6) / 7.4, 0, 1),
                    split=("flesh", "ribs", lambda c: np.linalg.norm(c - centre, axis=1) < .285))


def both(yaw=0.0):
    """Hull growth and turret growth in one record, in the space of the vehicle."""
    host = Host()
    h, t = (json.load(open(R.MESHES + "HuskTank_%s.json" % n)) for n in ("Hull", "Turret"))
    m, turn, pivot = [1, -1, 1], R.turn((0, 0, 1), yaw), host.at["Turret"]
    out = dict(h, bones=[dict(h["bones"][0])], sockets=[], legs=[], slots=h["slots"] + ["%s@HuskTank_Turret" % s for s in t["slots"]], lods=[])
    for a, b in zip(h["lods"], t["lods"]):
        p = (np.array(b["p"]) * m * .01 + host.at["MainTurretMesh"] - pivot) @ turn.T + pivot
        out["lods"].append(dict(p=(np.array(a["p"]) + host.at["Hull"] * [100, -100, 100]).tolist() + (p * [100, -100, 100]).tolist(), n=a["n"] + ((np.array(b["n"]) * m) @ turn.T * m).tolist(), uv=a["uv"] + b["uv"], c=a["c"] + b["c"],
                                w=[[[0, 1.0]]] * (len(a["p"]) + len(b["p"])), t=a["t"] + (np.array(b["t"]) + len(a["p"])).tolist(), s=a["s"] + [k + len(h["slots"]) for k in b["s"]]))
    return out, host


def clearance():
    """Turns the turret with its gun over the growth of the hull, and the growth of the turret over the hull. Prints the smallest distances between them, up and down."""
    from mathutils.bvhtree import BVHTree
    host = Host()
    h, t = (json.load(open(R.MESHES + "HuskTank_%s.json" % n))["lods"][0] for n in ("Hull", "Turret"))
    m = [.01, -.01, .01]
    low = np.array(h["p"]) * m + host.at["Hull"]
    high = np.array(t["p"]) * m + host.at["MainTurretMesh"]
    pivot = host.at["Turret"]
    tree = BVHTree.FromPolygons(low.tolist(), h["t"])
    steel = BVHTree.FromPolygons(host.parts["Hull"]["v"].tolist(), host.parts["Hull"]["f"].tolist())

    def dense(v, f, size=.10):
        out = [v]
        for a, b, c in v[f]:
            k = max(1, int(max(np.linalg.norm(b - a), np.linalg.norm(c - a), np.linalg.norm(c - b)) / size))
            if k > 1:
                out.append(np.array([a + (b - a) * i / k + (c - a) * j / k for i in range(k + 1) for j in range(k + 1 - i)]))
        return np.concatenate(out)

    def under(points, what):
        """How far points hang below the top of a surface in the same column; positive = into it."""
        worst = (-1e9, None)
        for p in points:
            q, *_ = what.ray_cast((p[0], p[1], 6), (0, 0, -1))
            if q is not None and q.z - p[2] > worst[0]:
                worst = (q.z - p[2], np.round(p, 2).tolist())
        return worst
    gun = lambda pitch: dense(host.moved("Turret", 0, pitch), host.parts["Turret"]["f"])
    tower = dense(host.parts["MainTurretMesh"]["v"], host.parts["MainTurretMesh"]["f"])
    grown = high[high[:, 2] < pivot[2] + .75]
    rows = []
    for yaw in range(0, 360, 10):
        spin = R.turn((0, 0, 1), yaw).T
        go = lambda q: (q - pivot) @ spin + pivot
        rows.append((yaw, under(go(gun(0)), tree), under(go(gun(-5)), tree), under(go(tower), tree), under(go(grown), tree), under(go(grown), steel), under(go(tower), steel)))
    for k, name in enumerate(("gun level / hull growth", "gun 5 down / hull growth", "turret / hull growth", "turret growth / hull growth", "turret growth / hull steel", "(game itself: turret / hull steel)"), 1):
        worst = max(rows, key=lambda r: r[k][0])
        hits = [r[0] for r in rows if r[k][0] > 0]
        print("PARTS clearance %s: %.1f cm at yaw %d, place %s; touches at %s" % (name, -worst[k][0] * 100, worst[0], worst[k][1], hits))
    for pitch in (0, 10, 20, 25):                                                 # the gun goes up inside the growth of its own turret
        g = BVHTree.FromPolygons(host.moved("Turret", 0, pitch).tolist(), host.parts["Turret"]["f"].tolist())
        own = BVHTree.FromPolygons(high.tolist(), t["t"])
        print("PARTS gun %d up / turret growth: %d faces cross" % (pitch, len(g.overlap(own))))
    track = next(np.array(c["points"]) for c in json.load(open(R.OUT + "Hosts/T34.json")) if c["name"] == "TrackMesh")
    for level, lod in enumerate(json.load(open(R.MESHES + "HuskTank_Hull.json"))["lods"]):
        q, f = np.array(lod["p"]) + [0, -2, 3], np.array(lod["t"])
        q = np.concatenate([q] + [np.einsum("ijk,j->ik", q[f], np.array(w)) for w in ((1 / 3, 1 / 3, 1 / 3), (.5, .5, 0), (0, .5, .5), (.5, 0, .5))])
        q = q[(abs(q[:, 1]) > 70) & (q[:, 2] < 125) & (q[:, 0] > -330) & (q[:, 0] < 300)]
        away = np.array([np.sqrt(((track - p) ** 2).sum(1).min()) for p in q])
        print("PARTS nearest track point, level %d: %.1f cm at %s" % (level, away.min(), q[away.argmin()].round(0).tolist()))
    front = (high[:, 0] > 1.35) & (abs(high[:, 1] - host.trunnion[1]) < .5)
    print("PARTS growth before x 1.35 in the width of the mantlet:", int(front.sum()), "; lowest hull growth over the tracks: %.2f m" % low[(abs(low[:, 1]) > .95) & (low[:, 0] > -3.05)][:, 2].min())


def husk_shots(d):
    clearance()
    look = lambda yaw=0, pitch=0: (lambda r: (r[0], lambda: r[1].draw(yaw, pitch)))(both(yaw))
    whole, tank_ = look()
    R.show(whole, [(0, {}, (0, 0, 0), None)], "HuskTank_rest.png", (-.4, 0, 1.6), 13.5, 26, 40, wide=1500, high=1050, also=tank_)
    R.show(whole, [(0, {}, (0, 0, 0), None)], "HuskTank_right.png", (-.4, 0, 1.6), 13.5, 24, -50, wide=1500, high=1050, also=tank_)
    R.show(whole, [(0, {}, (0, 0, 0), None)], "HuskTank_game.png", (0, 0, 1), 30, 56, 40, lens=54, wide=640, high=420, samples=64, also=tank_)
    if R.os.environ.get("PDU_SHOT") == "near":
        R.show(whole, [(0, {}, (0, 0, 0), None)], "HuskTank_near_roots.png", (-3.6, 0, .4), 4.5, 40, 215, wide=1300, high=900, also=tank_)
        R.show(whole, [(0, {}, (0, 0, 0), None)], "HuskTank_near_roof.png", (.2, .2, 2.5), 4.5, 45, 100, wide=1300, high=900, also=tank_)
        R.show(whole, [(0, {}, (0, 0, 0), None)], "HuskTank_near_front.png", (1.9, .2, 1.3), 4.0, 40, 30, wide=1300, high=900, also=tank_)
        R.show(whole, [(0, {}, (0, 0, 0), None)], "HuskTank_near_rear.png", (-2.7, .2, 1.3), 4.0, 42, 160, wide=1300, high=900, also=tank_)
    if "--quick" in ARGS:
        return
    R.show(whole, [(0, {}, (0, 0, 0), None)], "HuskTank_back.png", (-.6, 0, 1.4), 13.5, 28, 150, wide=1500, high=1050, also=tank_)
    R.show(whole, [(0, {}, (0, 0, 0), None)], "HuskTank_top.png", (-.6, 0, 1.4), 13.5, 80, 90, wide=1500, high=900, also=tank_)
    turned, tank2 = look(140, -5)
    R.show(turned, [(0, {}, (0, 0, 0), None)], "HuskTank_turned.png", (-.8, 0, 1.4), 13.5, 24, 130, wide=1500, high=1050, also=tank2)
    R.show(whole, [(n, {}, (0, (n - 1.5) * 4.6, 0), None) for n in range(4)], "HuskTank_levels.png", (-.6, 0, 1.4), 25, 36, 150, wide=1900, high=900)
    hull, host = json.load(open(R.MESHES + "HuskTank_Hull.json")), Host()
    lift, tip = V(0, 0, 0), ((0, 1, 0), -22)
    R.show(hull, [(0, dict(tail_01=((0, 0, 1), 16), tail_02=((0, 0, 1), 20), tail_03=((0, 0, 1), 20), body=((0, 0, 1), 8), head=((0, 0, 1), 14)), lift, None)], "HuskTank_moved_hull.png", (-3.0, 0, .7), 7.0, 34, 150, wide=1300, high=900,
           also=lambda: host.draw(offset=-host.at["Hull"], only=("Hull",)))
    R.show(d, [(0, dict(body=((0, 1, 0), -10), head=tip), lift + V(0, 0, 1), None)], "HuskTank_moved_turret.png", (-.3, 0, 2.6), 7.5, 20, 60, wide=1100, high=1100,
           also=lambda: host.draw(offset=V(0, 0, 1) - host.at["MainTurretMesh"], only=("MainTurretMesh", "Turret")))


BUILDS = dict(Burster=burster, HuskTank_Hull=husk_hull, HuskTank_Turret=husk_turret, Host=lambda: R.start("Host", ["Plain"]))
SHOTS = dict(Burster=burster_shots, HuskTank_Hull=lambda d: None, HuskTank_Turret=husk_shots, Host=host_look)
