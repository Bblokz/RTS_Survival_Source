"""Blender: import an exported FBX and render a top view plus an oblique view (CPU, workbench) for inspection.
Usage: blender -b --factory-startup -P bku_rail_inspect.py -- <in.fbx> <out_prefix>"""
import bpy, sys, math, mathutils
a = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=a[0])
for o in [o for o in bpy.context.scene.objects if o.name.startswith("UCX_")]:
    bpy.data.objects.remove(o)
objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
pts = [o.matrix_world @ mathutils.Vector(c) for o in objs for c in o.bound_box]
mn = mathutils.Vector([min(p[i] for p in pts) for i in range(3)]); mx = mathutils.Vector([max(p[i] for p in pts) for i in range(3)])
c = (mn + mx) / 2; size = max(mx - mn)
print("BOUNDS", [round(v, 3) for v in mn], [round(v, 3) for v in mx])
for o in objs:
    print("OBJ", o.name, len(o.data.vertices), [m.name for m in o.data.materials])
sc = bpy.context.scene
sc.render.engine = "BLENDER_WORKBENCH"
sc.display.shading.light = "STUDIO"; sc.display.shading.color_type = "RANDOM"
sc.display.shading.show_shadows = True; sc.display.shading.show_cavity = True
sc.render.resolution_x, sc.render.resolution_y = 1400, 900
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
for name, loc, ortho in (("top", c + mathutils.Vector((0, 0, size * 2)), True), ("obl", c + mathutils.Vector((size * 0.7, -size * 0.9, size * 0.8)), False)):
    cam.location = loc
    cam.rotation_euler = (c - loc).to_track_quat("-Z", "Y").to_euler()
    cam.data.type = "ORTHO" if ortho else "PERSP"
    cam.data.ortho_scale = size * 1.1
    sc.render.filepath = a[1] + "_" + name + ".png"
    bpy.ops.render.render(write_still=True)
