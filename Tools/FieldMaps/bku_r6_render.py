"""CPU preview render of a Field_BerlinKanal area (Blender, Cycles on the CPU: no GPU use while the shared card is
full). Input: r6/scene_<tag>.json + r6/fbx/<mesh>.v/.t raw geometry from bku_r6.export_scene, and the landscape
height raster. Clay materials, Ger_Berlin's sun (yaw -120, pitch -48), a game-like camera.

    blender -b -P bku_r6_render.py -- <scene tag> <out.png> <view>[;<view>...]
    view = name,tx,ty,yaw,pitch,arm[,fov]   (UE cm / degrees; yaw = camera heading, pitch < 0 looks down)

UE is left-handed (X fwd, Y right, Z up); Blender is right-handed: every point maps (x, -y, z) / 100 and rotations
R -> S R S with S = diag(1, -1, 1).
"""
import array
import json
import math
import os
import sys

import bpy
import mathutils

SAVED = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/"
R6 = SAVED + "r6/"
V = 883
SUN_YAW, SUN_PITCH = -120.0, -48.0


def ue(p):
    return mathutils.Vector((p[0] / 100.0, -p[1] / 100.0, p[2] / 100.0))


def heights(path):
    a = array.array("H")
    with open(path, "rb") as h:
        a.fromfile(h, V * V)
    return a


def hz(a, x, y):
    fx = min(max((x + 44100.0) / 100.0, 0.0), V - 1.001)
    fy = min(max((y + 44100.0) / 100.0, 0.0), V - 1.001)
    i, j = int(fx), int(fy)
    tx, ty = fx - i, fy - j
    h = lambda ii, jj: (a[jj * V + ii] - 32768.0) * 100.0 / 128.0
    return (h(i, j) * (1 - tx) * (1 - ty) + h(i + 1, j) * tx * (1 - ty) + h(i, j + 1) * (1 - tx) * ty +
            h(i + 1, j + 1) * tx * ty)


def clay(name, rgb, rough=0.9):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (rgb[0], rgb[1], rgb[2], 1.0)
    b.inputs["Roughness"].default_value = rough
    return m


def mat_for(label, mesh, mats):
    if label.startswith("BKU_Foot_") or "Foot" in mesh:
        return mats["foot"]
    if label.startswith(("BKU_R6_Garden", "BKU_R5_GY_Wall")) or "Garden" in mesh:
        return mats["garden"]
    if label.startswith(("BKU_Ruin_", "BKU_R6_Row", "BKU_R5_Church")):
        return mats["ruin"]
    if "Tree" in label or "Tree" in mesh or "Willow" in mesh:
        return mats["tree"]
    if label.startswith(("BKU_R6_POI", "BKU_P4_POI", "BKU_Radio")):
        return mats["poi"]
    return mats["prop"]


def build(tag, height_path):
    scene = json.load(open(R6 + "scene_%s.json" % tag))
    x0, x1, y0, y1 = scene["crop"]
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    mats = {"ground": clay("ground", (0.42, 0.40, 0.37)), "ruin": clay("ruin", (0.55, 0.36, 0.28)),
            "foot": clay("foot", (0.50, 0.47, 0.42)), "garden": clay("garden", (0.62, 0.58, 0.50)),
            "tree": clay("tree", (0.18, 0.15, 0.12)), "poi": clay("poi", (0.35, 0.38, 0.45), 0.6),
            "prop": clay("prop", (0.45, 0.43, 0.40))}
    # ground: 1 m grid over the crop + 40 m
    a = heights(height_path)
    m = 4000.0
    gx0, gx1, gy0, gy1 = x0 - m, x1 + m, y0 - m, y1 + m
    nx, ny = int((gx1 - gx0) / 100.0) + 1, int((gy1 - gy0) / 100.0) + 1
    verts = []
    for i in range(nx):
        for j in range(ny):
            x, y = gx0 + i * 100.0, gy0 + j * 100.0
            verts.append((x / 100.0, -y / 100.0, hz(a, x, y) / 100.0))
    faces = []
    for i in range(nx - 1):
        for j in range(ny - 1):
            k = i * ny + j
            faces.append((k, k + ny, k + ny + 1, k + 1))
    me = bpy.data.meshes.new("ground")
    me.from_pydata(verts, [], faces)
    me.materials.append(mats["ground"])
    ob = bpy.data.objects.new("ground", me)
    bpy.context.scene.collection.objects.link(ob)
    # meshes
    cache = {}
    S = mathutils.Matrix.Diagonal((1.0, -1.0, 1.0, 1.0))
    for r in scene["rows"]:
        name = r["mesh"]
        if name not in cache:
            vp, tp = R6 + "fbx/%s.v" % name, R6 + "fbx/%s.t" % name
            if not os.path.exists(tp):
                cache[name] = None
                continue
            vs, ts = array.array("f"), array.array("i")
            with open(vp, "rb") as h:
                vs.frombytes(h.read())
            with open(tp, "rb") as h:
                ts.frombytes(h.read())
            verts = [(vs[k] / 100.0, -vs[k + 1] / 100.0, vs[k + 2] / 100.0) for k in range(0, len(vs), 3)]
            faces = [(ts[k], ts[k + 2], ts[k + 1]) for k in range(0, len(ts), 3)]   # mirror flips winding
            md = bpy.data.meshes.new(name)
            md.from_pydata(verts, [], faces)
            md.validate()
            md.materials.append(mats["prop"])
            cache[name] = md
        md = cache[name]
        if md is None:
            continue
        q = r["q"]
        R = mathutils.Quaternion((q[3], q[0], q[1], q[2])).to_matrix().to_4x4()
        Rm = S @ R @ S
        T = mathutils.Matrix.Translation(ue(r["t"]))
        Sc = mathutils.Matrix.Diagonal((r["s"][0], r["s"][1], r["s"][2], 1.0))
        o = bpy.data.objects.new(r["label"], md)
        o.matrix_world = T @ Rm @ Sc
        bpy.context.scene.collection.objects.link(o)
        o.material_slots[0].link = "OBJECT"
        o.material_slots[0].material = mat_for(r["label"], name, mats)
    # sun
    p, y_ = math.radians(SUN_PITCH), math.radians(SUN_YAW)
    d = mathutils.Vector((math.cos(p) * math.cos(y_), -math.cos(p) * math.sin(y_), math.sin(p)))
    sd = bpy.data.lights.new("sun", "SUN")
    sd.energy = 4.0
    sd.angle = math.radians(1.5)
    so = bpy.data.objects.new("sun", sd)
    so.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(so)
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.6, 0.68, 1.0)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.45
    bpy.context.scene.world = w


def render(out, views):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = 1280, 720
    sc.view_settings.view_transform = "Standard"
    cam_d = bpy.data.cameras.new("cam")
    cam = bpy.data.objects.new("cam", cam_d)
    sc.collection.objects.link(cam)
    sc.camera = cam
    for v in views:
        f = v.split(",")
        name, tx, ty, yaw, pitch, arm = f[0], *map(float, f[1:6])
        fov = float(f[6]) if len(f) > 6 else 50.0
        hz_ = 0.0
        p, y_ = math.radians(pitch), math.radians(yaw)
        fwd = mathutils.Vector((math.cos(p) * math.cos(y_), math.cos(p) * math.sin(y_), math.sin(p)))   # UE
        tgt = mathutils.Vector((tx, ty, hz_))
        pos = tgt - fwd * arm
        cam.location = ue(pos)
        fb = mathutils.Vector((fwd.x, -fwd.y, fwd.z))
        cam.rotation_euler = fb.to_track_quat("-Z", "Y").to_euler()
        cam_d.angle = math.radians(fov)
        cam_d.clip_end = 2000.0
        sc.render.filepath = out.replace(".png", "_%s.png" % name)
        bpy.ops.render.render(write_still=True)
        print("rendered", sc.render.filepath)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    tag, out, views = argv[0], argv[1], argv[2].split(";")
    height = argv[3] if len(argv) > 3 else SAVED + "terrain/BKU_height.raw"
    build(tag, height)
    render(out, views)


main()
