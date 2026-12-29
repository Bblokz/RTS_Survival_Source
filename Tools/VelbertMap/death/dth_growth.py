"""The living part: Knot (roots that burst from the canister), Briar_A/B/C (thorn canes to 3 m) and the earth rim round the canister.

    blender.exe --background --python dth_growth.py -- [Knot] [Briars] [Rim] [--draft]
Sculpting and baking with ../ParisOrganisms/organism_lib.py (read only). Vertex colour: R swell weight, G vessel, B occlusion, A height share.
"""
import importlib.util
import json
import math
import os
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dth_mesh as dm

spec = importlib.util.spec_from_file_location("organism_lib", "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisOrganisms/organism_lib.py")
lib = importlib.util.module_from_spec(spec)
sys.dont_write_bytecode = True
spec.loader.exec_module(lib)
OUT = "V:/RR_Velbert/death/"
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "--draft" in ARGS
REPORT = {}


def polar(radius, degrees, z=0.0):
    a = math.radians(degrees)
    return np.array([radius * math.cos(a), radius * math.sin(a), z])


def note(obj, extra=None):
    co = lib.coords(obj) * 100
    REPORT[obj.name] = dict(tris=lib.triangles(obj), min_cm=co.min(0).round(1).tolist(), max_cm=co.max(0).round(1).tolist(), **(extra or {}))


def thorn(b, at, along, length, thick):
    along = along / max(np.linalg.norm(along), 1e-6)
    side = np.array([0, 0, length * .16])
    b.tube([at - along * thick, at + along * length * .5, at + along * length + side], [thick, thick * .5, .008], k=.05, glow=1.0)


def knot():
    r = np.random.default_rng(61)
    b = lib.Body((-3.6, -3.6, -.45), (3.6, 3.6, 2.7), .034, 61)
    b.ellipsoid((0, 0, .05), (1.35, 1.2, 1.0), k=.5)
    b.ellipsoid((.35, -.25, .85), (.8, .75, .75), k=.4)
    b.mould(.08, lib.Noise(62, .6, 3))
    roots = []
    for n in range(13):                                           # each root climbs over the heart, then runs out and dives
        a = n * 360 / 13 + r.uniform(-10, 10)
        sweep, top, far = r.uniform(45, 100) * r.choice([-1, 1]), r.uniform(.9, 1.85), r.uniform(2.6, 3.2)
        path = []
        for i in range(15):
            t = i / 14
            d = .35 + (far - .35) * t ** 1.15
            z = top * (1 - t) ** 1.25 * (1 + .55 * math.sin(math.pi * min(t * 2.2, 1))) + .16 * math.sin(t * 9 + n) * (1 - t) - .12 * t
            path.append(polar(d, a - sweep * (1 - t) ** 1.4 + 7 * math.sin(t * 8 + n), z))
        thick = r.uniform(.17, .30)
        radii = [thick * (1 - .72 * (i / 14)) * (1 + .13 * math.sin(i * 1.9 + n)) for i in range(15)]
        roots.append((path, radii))
        b.tube(path, radii, k=.10, vess=.55)
        for strand in (0, 1):                                     # cords wound round the root
            wound = []
            for i in range(14):
                along = path[i + 1] - path[i]
                along = along / np.linalg.norm(along)
                u = np.cross(along, (0, 0, 1.0))
                u /= max(np.linalg.norm(u), 1e-6)
                w, ph = np.cross(along, u), i * .95 + strand * math.pi
                wound.append(path[i] + (u * math.cos(ph) + w * math.sin(ph)) * radii[i] * .92)
            b.tube(wound, [q * .34 for q in radii[:14]], k=.04, vess=1.0)
    for path, radii in roots:
        for i in range(2, 12):
            if r.random() < .62:
                up = np.array([r.normal() * .6, r.normal() * .6, 1.0])
                thorn(b, path[i] + (0, 0, radii[i] * .6), up, r.uniform(.30, .62) * (1.1 - i / 18), radii[i] * .38)
    b.flush_vessels()
    points, quads = b.mesh(lambda c: c[:, 2] > -.06)
    high, low = lib.new_object("high", points, quads), lib.new_object("SM_VEL_DTH_Knot", points, quads)
    lib.reduce_to(low, 4600)
    lib.unwrap(low, margin=.005)
    lib.subdivide(high)
    p, n = lib.coords(high), lib.normals(high)
    laid, horn = np.clip(b.sample(b.vess, p), 0, 1), np.clip(b.sample(b.glow, p), 0, 1)
    bark = np.abs(lib.Noise(63, 3.0, 3, stretch=(1, 1, 3))(p))
    wart = np.clip(lib.Noise(64, 5.0, 2)(p) - .9, 0, 1)
    lib.set_coords(high, p + n * ((.030 * bark + .035 * wart) * (1 - .85 * horn))[:, None])
    lib.point_colour(high, "Masks", np.stack([np.zeros_like(laid), laid, horn, np.ones_like(laid)], -1))
    p = lib.coords(low)
    low.data.polygons.foreach_set("use_smooth", [True] * len(low.data.polygons))
    shade = np.ones(len(p), np.float32)
    if not DRAFT:
        lib.bake(high, low, OUT + "maps", "VEL_DTH_Knot", 1024, extrusion=.07, reach=.22, ao_distance=.8, samples=24)
        lib.check_bake(OUT + "maps/T_VEL_DTH_Knot_N.png")
        shade = lib.sample_vertices(low, OUT + "maps/T_VEL_DTH_Knot_M.png", 0)
    layer = low.data.attributes.new("kind", "INT", "FACE")
    layer = low.data.attributes.new("rest", "FLOAT_VECTOR", "POINT")
    layer.data.foreach_set("vector", p.ravel())
    maps = dm.texel_maps([low], 1024, ao_size=8, rays=1)
    np.savez_compressed(OUT + "maps/knot.npz", pos=maps["pos"], nor=maps["nor"], kind=maps["kind"], px_per_m=maps["px_per_m"])
    low.data.attributes.remove(low.data.attributes["kind"])
    low.data.attributes.remove(low.data.attributes["rest"])
    colour = np.stack([lib.smoothstep(.15, 1.4, p[:, 2]), np.clip(b.sample(b.vess, p), 0, 1), shade, np.clip(p[:, 2] / 2.2, 0, 1)], -1)
    finish(low, colour)
    bpy.data.objects.remove(high)


def finish(obj, colour):
    lib.point_colour(obj, "Weights", colour.astype(np.float32))
    obj.data.materials.clear()
    obj.data.materials.append(bpy.data.materials.get("Growth") or bpy.data.materials.new("Growth"))
    lib.export_fbx(OUT + "fbx/%s.fbx" % obj.name, [obj])
    note(obj)


BARK, HORN = .74, (.77, .99)                                      # U ranges in the bark texture; V repeats every metre


def briar(name, seed, canes):
    r = np.random.default_rng(seed)
    points, faces, uvs, colours = [], [], [], []
    top = max(c[2] for c in canes)

    def add(q, uv, colour):
        points.append(q)
        colours.append((*colour, min(max(q[2], 0) / top, 1)))
        return len(points) - 1

    for foot, yaw, height, reach, thick, twist in canes:
        out, side, rings, sides = polar(1, yaw), polar(1, yaw + 90), 13, 6
        path = []
        for i in range(rings):
            t = i / (rings - 1)
            z = height * math.sin(math.pi * min(t * .78, 1)) / math.sin(math.pi * .5)
            wind = .10 * height * math.sin(t * 6.5 + twist) * (.3 + t)
            path.append(np.array([*foot, 0.0]) + out * reach * t ** 1.5 + side * wind + (0, 0, z - (.12 if i == 0 else 0)))
        length, ring_ids, frames = 0.0, [], []
        for i in range(rings):
            t = i / (rings - 1)
            along = path[min(i + 1, rings - 1)] - path[max(i - 1, 0)]
            along /= np.linalg.norm(along)
            u = np.cross(along, side + (0, 0, .01))
            u /= np.linalg.norm(u)
            w = np.cross(along, u)
            length += np.linalg.norm(path[i] - path[i - 1]) if i else 0
            size = thick * (1.75 - 1.5 * t) * (1 + .12 * math.sin(i * 2.3 + seed)) + .012
            ids = []
            for s in range(sides + 1):
                a = 2 * math.pi * s / sides + twist * t
                d = u * math.cos(a) + w * math.sin(a)
                ids.append(add(path[i] + d * size, None, (t, .5, .35 + .65 * min(path[i][2] / .6, 1) if path[i][2] > 0 else .3)))
            ring_ids.append((ids, length))
            frames.append((along, u, w, size, t))
        for (a, la), (b, lb) in zip(ring_ids[:-1], ring_ids[1:]):
            for s in range(sides):
                faces.append((a[s], a[s + 1], b[s + 1], b[s]))
                u0, u1 = BARK * s / sides, BARK * (s + 1) / sides
                uvs.append(((u0, la), (u1, la), (u1, lb), (u0, lb)))
        tip = add(path[-1] + frames[-1][0] * thick * 3 - (0, 0, .05), None, (1, .5, 1))
        ids, le = ring_ids[-1]
        for s in range(sides):
            faces.append((ids[s], ids[s + 1], tip))
            uvs.append(((HORN[0], .1), (HORN[1], .1), ((HORN[0] + HORN[1]) / 2, .5)))
        for i in range(1, rings - 1):                             # thorns lean back to the root, as on a bramble
            for _ in range(2 if i > 2 else 1):
                along, u, w, size, t = frames[i]
                a = r.uniform(0, 6.28)
                d = u * math.cos(a) + w * math.sin(a)
                across = np.cross(along, d)
                at = path[i] + d * size * .7 + along * r.uniform(-.06, .06)
                long, wide = r.uniform(.17, .32) * (1.15 - .45 * t), size * .62 + .012
                base = [add(at + along * wide * 1.5, None, (t, 0, .8)), add(at - along * wide * 1.2 + across * wide, None, (t, 0, .8)),
                        add(at - along * wide * 1.2 - across * wide, None, (t, 0, .8))]
                point = add(at + d * long - along * long * .35, None, (t, 0, 1))
                for j in range(3):
                    faces.append((base[j], base[(j + 1) % 3], point))
                    uvs.append(((HORN[0], .02), (HORN[1], .02), ((HORN[0] + HORN[1]) / 2, .98)))
    mesh = bpy.data.meshes.new("SM_VEL_DTH_" + name)
    mesh.from_pydata([tuple(p) for p in points], [], faces)
    mesh.polygons.foreach_set("use_smooth", [True] * len(faces))
    layer = mesh.uv_layers.new(name="UVMap")
    layer.data.foreach_set("uv", np.array([c for f in uvs for c in f], np.float32).ravel())
    obj = bpy.data.objects.new("SM_VEL_DTH_" + name, mesh)
    bpy.context.collection.objects.link(obj)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    # outward? volume of a closed-ish shape must be positive
    co = lib.coords(obj)
    tri = np.array([p.vertices[:] for p in mesh.polygons])
    volume = np.einsum("ij,ij->i", co[tri[:, 0]], np.cross(co[tri[:, 1]], co[tri[:, 2]])).sum() / 6
    print("VOLUME", name, volume)
    dm.face_out_mesh(mesh)                                        # every cane and thorn for itself, not the whole at once
    finish(obj, np.array(colours))


def briars():
    briar("Briar_A", 3, [((.05, .02), 15, 2.9, 1.55, .075, .4), ((-.12, .1), 140, 2.35, 1.35, .062, 1.7), ((0, -.16), 255, 1.9, 1.5, .055, 2.9),
                         ((.16, .12), 75, 1.35, .95, .045, 4.0)])
    briar("Briar_B", 5, [((0, .05), 200, 2.45, 1.7, .07, .9), ((.13, -.08), 325, 1.95, 1.25, .056, 2.2), ((-.13, -.05), 85, 1.45, 1.3, .05, 3.6)])
    briar("Briar_C", 8, [((.04, 0), 110, 1.85, 1.45, .06, 1.2), ((-.1, .08), 235, 1.5, 1.3, .052, .2), ((.08, -.12), 345, 1.15, 1.35, .045, 2.6),
                         ((-.05, -.12), 290, .8, 1.05, .04, 5.0)])


SKIN = dict(straw=(-.70, .15), green=(-.40, .15), stone=(-.70, -.15), clod=(-.40, -.15))     # metres in the top view, 30 cm each


def rim():
    """Earth thrown up in 1944 by the falling canister: a worn horseshoe, open to the tail (+X), that runs out into the ground in tongues.
    Loose clods, slate stones and grass tufts lie on it and up to two metres round it."""
    n, rows, tile = 80, 14, 9.0
    noise, small, r = lib.Noise(71, .7, 3), lib.Noise(72, 2.6, 2), np.random.default_rng(9)
    points, faces, uvs, up = [], [], [], []
    top = lambda q: (.5 + q[0] / tile, .5 + q[1] / tile)

    def reach(a):
        """Radius of the mound's foot in this direction: lobes of three sizes, no ellipse."""
        out = np.array([math.cos(a), math.sin(a) * .86, 0])
        closed = lib.smoothstep(-.95, .15, -math.cos(a))
        return out, closed, (2.35 + 1.0 * closed) * (1 + .05 * float(noise(out * 1.3 + (4, 0, 0))) + .05 * float(small(out * 1.5 + (1, 2, 0))) + .03 * float(small(out * 3.1 + (5, 1, 0))) + .018 * float(small(out * 7 + (2, 6, 0))))

    def surface(out, closed, far, t):
        inner = .47 + .33 * (1 - closed)
        q = out * (inner + (far - inner) * t) + (-.55, 0, 0)
        hill = math.sin(math.pi * min((t * .92) ** .70, 1)) ** 1.7 * (.10 + .44 * closed)
        lumps = .085 * float(noise(q * 1.6)) + .055 * float(small(q)) + .035 * float(small(q * 2.7 + (3, 3, 3)))
        q[2] = hill - .10 * (1 - t) ** 2 + lumps * min(1, 5 * t) * (1 - .35 * t) + .02 * (1 - t)
        return q

    for i in range(rows):
        for s in range(n + 1):
            out, closed, far = reach(2 * math.pi * (s % n) / n)
            if i == rows - 1:                                      # the foot dives deep: the ground under it is not flat
                q = surface(out, closed, far * 1.05, 1.0)
                q[2] = -.42
            else:
                q = surface(out, closed, far, i / (rows - 2))
                q[2] -= .05 * (i == rows - 2)
            points.append(q)
            uvs.append(top(q))
    for i in range(rows - 1):
        for s in range(n):
            faces.append((i * (n + 1) + s, (i + 1) * (n + 1) + s, (i + 1) * (n + 1) + s + 1, i * (n + 1) + s + 1))
    ground = len(points)

    def lie(a, share):
        """Point on the mound (share below 1) or on the ground beyond its foot."""
        out, closed, far = reach(a)
        if share < 1:
            return surface(out, closed, far, share)
        return out * far * share + (-.55, 0, 0)

    def loose(at, size, skin, flat):
        base, k = len(points), 5
        ring = lambda z, w: [(math.cos(v * 2 * math.pi / k) * w * r.uniform(.55, 1.3), math.sin(v * 2 * math.pi / k) * w * r.uniform(.55, 1.3), z + r.uniform(-.2, .2)) for v in range(k)]
        q = np.array(ring(-.35, .9) + ring(.35, .75) + [(r.uniform(-.4, .4), r.uniform(-.4, .4), .55)]) * size * (1, 1, flat * (.7 if skin == "stone" else 1))
        q = q @ dm.turn("z", r.uniform(0, 90))[:3, :3].T @ dm.turn("x", r.uniform(-22, 22))[:3, :3].T
        points.extend(list(q + at))
        cx, cy = SKIN[skin]
        uvs.extend([(.5 + (cx + v[0] / size * .10) / tile, .5 + (cy + (v[1] / size * .6 + v[2] / size * .5) * .10) / tile) for v in q])
        for v in range(k):
            w = (v + 1) % k
            faces.append((base + v, base + w, base + k + w, base + k + v))
            faces.append((base + k + v, base + k + w, base + 2 * k))

    def tuft(at, size, skin):
        cx, cy = SKIN[skin]
        for _ in range(int(r.integers(9, 14))):
            a, lean, long = r.uniform(0, 2 * math.pi), r.uniform(.45, 1.15), size * r.uniform(.6, 1.15)
            along, side = np.array([math.cos(a), math.sin(a), 0]), np.array([-math.sin(a), math.cos(a), 0]) * .012
            root = at + along * .03
            bend = root + along * long * .5 * math.sin(lean) + (0, 0, long * .5 * math.cos(lean) + .02)
            tip = root + along * long * math.sin(lean) * 1.05 + (0, 0, long * .8 * math.cos(lean))
            base = len(points)
            points.extend([root - side, root + side, bend + side, bend - side, tip])
            uvs.extend([(.5 + (cx + u) / tile, .5 + (cy + v) / tile) for u, v in ((-.12, -.05), (-.12, .05), (0, .05), (0, -.05), (.12, 0))])
            up.extend(range(base, base + 5))
            faces.extend([(base, base + 1, base + 2, base + 3), (base + 3, base + 2, base + 4), (base + 3, base + 2, base + 1, base), (base + 4, base + 2, base + 3)])

    for _ in range(30):                                            # on the mound, more toward its foot
        loose(lie(r.uniform(.5, 5.8), r.uniform(.25, .97)), r.uniform(.05, .15), r.choice(["clod", "clod", "stone"]), .8)
    for _ in range(40):                                            # beyond it: thinner and smaller with the distance
        share = 1 + .62 * r.uniform(0, 1) ** 1.7
        loose(lie(r.uniform(0, 6.28), share), r.uniform(.05, .15) * (1.45 - .6 * share), r.choice(["clod", "clod", "stone"]), .75)
    for _ in range(26):
        share = r.uniform(.55, 1.30)
        tuft(lie(r.uniform(0, 6.28), share) - (0, 0, .02), r.uniform(.22, .40), r.choice(["straw", "straw", "green"]))
    mesh = bpy.data.meshes.new("SM_VEL_DTH_EarthRim")
    mesh.from_pydata([tuple(q) for q in points], [], faces)
    mesh.polygons.foreach_set("use_smooth", [min(f) < ground or f[0] in up for f in faces])
    layer = mesh.uv_layers.new(name="UVMap")
    index = np.array([l.vertex_index for l in mesh.loops])
    layer.data.foreach_set("uv", np.array(uvs, np.float32)[index].ravel())
    blades, normals = set(up), []
    mesh.use_auto_smooth, mesh.auto_smooth_angle = True, math.pi      # Blender 4.0 keeps split normals only with this
    mesh.calc_normals_split()
    corner = [tuple(loop.normal) for loop in mesh.loops]
    for at, vertex in enumerate(index):                            # blades are lit as the ground they stand on
        normals.append((0, 0, 1) if int(vertex) in blades else corner[at])
    mesh.normals_split_custom_set(normals)
    obj = bpy.data.objects.new(mesh.name, mesh)
    bpy.context.collection.objects.link(obj)
    if np.mean([q.normal[2] for q in mesh.polygons][:(rows - 2) * n]) < 0:
        raise RuntimeError("rim faces down")
    obj.data.materials.append(bpy.data.materials.new("Earth"))
    lib.export_fbx(OUT + "fbx/%s.fbx" % obj.name, [obj])
    note(obj)


for name, work in (("Knot", knot), ("Briars", briars), ("Rim", rim)):
    if name in ARGS or not [a for a in ARGS if not a.startswith("-")]:
        lib.reset()
        work()
        bpy.ops.wm.save_as_mainfile(filepath="V:/RR_Velbert/blender/death/vel_dth_%s.blend" % name.lower(), compress=True)
        json.dump(REPORT, open(OUT + "maps/growth_%s.json" % name.lower(), "w"), indent=1)
        print("REPORT", json.dumps(REPORT))
        REPORT = {}
