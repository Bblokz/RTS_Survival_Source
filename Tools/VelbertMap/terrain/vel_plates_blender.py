"""Seven torn boiler plates beside the scrap heap: rolled, folded and thrown down at different angles (round 8, instead of the flat Paris plates).
    python ../run_locked.py preview vel-terrain -- D:/Blender/BlenderSoftware/4.0/blender.exe -b -P vel_plates_blender.py    -> r8/fbx/SM_VEL_ScrapPlates.fbx + picture
Pivot on the ground in the middle. One slot; MI_VEL_IronPile reads the true facets, so the bends show without a normal map."""
import math
import random

import bpy
from mathutils import Euler, Vector

OUT = "V:/RR_Velbert/terrain/r8/"
rnd = random.Random(8)
# length, width (m), roll of the sheet (degrees over its length), fold at a corner (degrees), where x y z, turned rx ry rz
PLATES = [(2.6, 1.5, 34, 28, (0.0, 0.0, 0.12), (4, -3, 20)), (2.1, 1.3, -52, 40, (0.55, 0.65, 0.42), (-14, 22, 75)), (1.9, 1.2, 70, -35, (-0.75, 0.45, 0.40), (24, -12, 140)), (2.3, 1.1, -26, 55, (0.35, -0.75, 0.34), (-26, 8, -12)),
          (1.5, 1.2, 95, 30, (-0.85, -0.65, 0.26), (10, 30, 55)), (1.2, 0.9, 20, -60, (1.55, -0.35, 0.10), (6, -8, 100)), (1.6, 0.8, -110, 20, (-0.1, 0.25, 0.85), (38, 16, 32))]
NX, NY, THICK = 5, 3, 0.018


def plate(length, width, roll, fold):
    """A sheet rolled about its width, one corner folded over, one end torn."""
    tear = [rnd.uniform(-0.16, 0.05) for _ in range(NY + 1)]
    top = []
    for i in range(NX + 1):
        for j in range(NY + 1):
            u, v = i / NX - 0.5, j / NY - 0.5
            x = u * length + (tear[j] if i == NX else 0.0)
            y = v * width + (rnd.uniform(-0.03, 0.03) if j in (0, NY) else 0.0)
            a = math.radians(roll) * u
            r = length / max(abs(math.radians(roll)), 1e-3)
            s = math.copysign(1.0, roll)
            z = s * r * (1.0 - math.cos(a))
            x = r * math.sin(abs(a)) * math.copysign(1.0, u) + (x - u * length)
            over = max((u + 0.5) * 0.9 + (v + 0.5) * 0.7 - 1.12, 0.0) * length                 # the corner past a slanting line
            z += over * math.sin(math.radians(fold))
            x -= over * (1.0 - math.cos(math.radians(fold))) * 0.8
            z += 0.035 * math.sin(3.1 * u * math.pi + length) * math.sin(2.3 * v * math.pi + width)      # dents
            top.append(Vector((x, y, z)))
    n, w = len(top), NY + 1
    verts = top + [p - Vector((0, 0, THICK)) for p in top]
    faces = [(i * w + j, (i + 1) * w + j, (i + 1) * w + j + 1, i * w + j + 1) for i in range(NX) for j in range(NY)]
    faces += [tuple(n + k for k in reversed(f)) for f in faces]
    rim = [j for j in range(w)] + [i * w + NY for i in range(1, NX + 1)] + [NX * w + j for j in range(NY - 1, -1, -1)] + [i * w for i in range(NX - 1, 0, -1)]
    faces += [(rim[k], rim[(k + 1) % len(rim)], n + rim[(k + 1) % len(rim)], n + rim[k]) for k in range(len(rim))]
    return verts, faces


bpy.ops.wm.read_factory_settings(use_empty=True)
verts, faces = [], []
for length, width, roll, fold, at, turn in PLATES:
    v, f = plate(length, width, roll, fold)
    m = Euler([math.radians(q) for q in turn]).to_matrix()
    v = [m @ p for p in v]
    low = min(p.z for p in v)
    v = [p + Vector((at[0], at[1], at[2] - 0.35 * low)) for p in v]
    faces += [tuple(len(verts) + k for k in q) for q in f]
    verts += v
low = min(p.z for p in verts)
verts = [p - Vector((0, 0, low)) for p in verts]
me = bpy.data.meshes.new("SM_VEL_ScrapPlates")
me.from_pydata(verts, [], faces)
me.materials.append(bpy.data.materials.new("Iron"))
uv = me.uv_layers.new(name="UVMap")
for loop in me.loops:
    p = me.vertices[loop.vertex_index].co
    uv.data[loop.index].uv = (p.x, p.y)
ob = bpy.data.objects.new("SM_VEL_ScrapPlates", me)
bpy.context.collection.objects.link(ob)
bpy.context.view_layer.objects.active = ob
ob.select_set(True)
import bmesh
bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bmesh.ops.triangulate(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
print("PLATES tris", len(me.polygons), "size", [round(q, 2) for q in ob.dimensions])
bpy.ops.export_scene.fbx(filepath=OUT + "fbx/SM_VEL_ScrapPlates.fbx", use_selection=True, object_types={"MESH"}, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False, axis_forward="-Y", axis_up="Z")
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sun.data.energy = 3.0; sun.rotation_euler = (math.radians(49), 0, math.radians(140)); bpy.context.collection.objects.link(sun)
bpy.ops.mesh.primitive_plane_add(size=12)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); bpy.context.collection.objects.link(cam)
cam.location = (0, -7.5, 9.0); cam.rotation_euler = (math.radians(40), 0, 0)
S = bpy.context.scene; S.camera = cam; S.render.engine = "BLENDER_WORKBENCH"; S.display.shading.light = "STUDIO"; S.display.shading.show_shadows = True; S.display.shading.show_cavity = True
S.render.resolution_x, S.render.resolution_y = 900, 600; S.render.filepath = OUT + "plates.png"
bpy.ops.render.render(write_still=True)
