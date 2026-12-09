"""Blender: preview the round-15 rail meshes next to plain track panels (Workbench, random colours per object).
    blender -b --factory-startup -P bku_rail_preview.py -- <meshes dir> <track.fbx> <yard json> <out prefix>"""
import bpy, json, math, sys, glob, os
a = sys.argv[sys.argv.index("--") + 1:]
D, TRACK, YARD, OUTP = a
bpy.ops.wm.read_factory_settings(use_empty=True)
Y = json.load(open(YARD))
bpy.ops.import_scene.fbx(filepath=D + "/SM_BKU_YardThroat.fbx")
thr = bpy.context.selected_objects[0]
# main line panels (the HISM's): 10 m track panels west + east of T1 on the main
bpy.ops.import_scene.fbx(filepath=TRACK)
for o in [o for o in bpy.context.scene.objects if o.name.startswith("UCX_")]:
    bpy.data.objects.remove(o)
tr = [o for o in bpy.context.selected_objects if o.type == "MESH" and not o.name.startswith("UCX")][0]
h = math.radians(Y["main_yaw"])
for k in range(-3, 9):
    o = tr.copy(); o.data = tr.data
    bpy.context.scene.collection.objects.link(o)
    # UE pivot = rails' centre - 0.3 (left) ... rails centre on the main at s = k*985 from T1; Blender y = -UE y
    ux, uy = math.cos(h), math.sin(h)
    px, py = k * 985.0 * ux - (-12.0 + 12.0) * uy, k * 985.0 * uy
    o.location = (px * 0.01, -py * 0.01, (Y["main_bed"] - 35.0) * 0.01)
    o.rotation_euler = (0, 0, -h)
    o.scale = (0.01, 0.01, 0.01)
bpy.data.objects.remove(tr)
sc = bpy.context.scene
sc.render.engine = "BLENDER_WORKBENCH"
sc.display.shading.color_type = "RANDOM"
if os.environ.get("PREV_MAT"):
    sc.display.shading.color_type = "MATERIAL"
    for i, m in enumerate(thr.data.materials):
        m.diffuse_color = [(0.55, 0.35, 0.2, 1), (0.6, 0.6, 0.62, 1)][i % 2]
sc.display.shading.light = "STUDIO"
sc.render.resolution_x, sc.render.resolution_y = 1600, 900
cam = bpy.data.cameras.new("c"); co = bpy.data.objects.new("c", cam); sc.collection.objects.link(co); sc.camera = co
cam.clip_end = 10000
def shot(name, x, y, z, rx, rz, lens=35):
    co.location = (x, y, z); co.rotation_euler = (math.radians(rx), 0, math.radians(rz)); cam.lens = lens
    sc.render.filepath = OUTP + name + ".png"; bpy.ops.render.render(write_still=True)
# T1 at origin; Blender y = -UE y. The lead goes east and to +UE y (north) = Blender -y
if os.environ.get("PREV_MAT"):
    for o in list(sc.objects):
        if o.type == "MESH" and o is not thr:
            bpy.data.objects.remove(o)
    shot("_m1", 6, 0, 14, 0, 0, 35)
    shot("_m2", 18, -1, 14, 0, 0, 35)
    raise SystemExit
shot("_top", 60, -10, 260, 0, 0, 24)
shot("_t1", 12, 2, 18, 50, -60, 30)
shot("_t2", 82, -22, 22, 50, -70, 30)
shot("_t1top", 15, -2, 40, 0, 0, 35)
