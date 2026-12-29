"""Stones of the roads and the hill in Blender (background): kerb rows, verge scatter, guard stone, milestone, road-mender's heap, slate scree, fallen blocks.

    python ../run_locked.py preview vel-terrain -- blender.exe -b -P vel_stones_blender.py       -> V:/RR_Velbert/terrain/fbx/SM_VEL_*.fbx + picture

One material slot each ("Gravel" or "Slate"); UV: 1 = the 2 m of T_VEL_Rock.
Vertex colour: R = tone of the single stone, G = dirt at its foot. Pivot on the ground."""
import math
import random
import sys

import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector, noise

sys.path.insert(0, "V:/RR_Velbert/terrain")
OUT = "V:/RR_Velbert/terrain/fbx/"
rnd = random.Random(1945)


def stone(size, cuts=9, subdiv=2, rough=0.10, round_=0.0):
    """One stone as (verts, faces): a ball cut by planes, a little uneven. size = half axes in m."""
    import bmesh
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0)
    planes = []
    for k in range(6):                                                                 # six main breaks, a little out of square, then the chipped corners
        n = Vector([0, 0, 0])
        n[k // 2] = 1.0 if k % 2 else -1.0
        planes.append(((n + Vector((rnd.gauss(0, 0.16), rnd.gauss(0, 0.16), rnd.gauss(0, 0.16)))).normalized(), rnd.uniform(0.50, 0.68)))
    for _ in range(cuts):
        n = Vector((rnd.gauss(0, 1), rnd.gauss(0, 1), rnd.gauss(0, 1))).normalized()
        planes.append((n, rnd.uniform(0.62, 0.88)))
    seed = Vector((rnd.uniform(-50, 50), rnd.uniform(-50, 50), 0))
    for v in bm.verts:
        p = v.co.copy()
        for n, d in planes:
            over = p.dot(n) - d
            if over > 0:
                p -= n * over * (1.0 - round_)
        p *= 1.0 + rough * noise.noise(p * 2.1 + seed)
        v.co = Vector((p.x * size[0], p.y * size[1], p.z * size[2])) / 0.68
    bm.normal_update()
    v = [x.co.copy() for x in bm.verts]
    f = [[x.index for x in q.verts] for q in bm.faces]
    bm.free()
    return v, f


def build(name, stones, tile, slot):
    """stones: [(verts, faces, matrix, tone)]"""
    verts, faces, cols, uvs = [], [], [], []
    for v, f, m, tone in stones:
        base = len(verts)
        w = [m @ p for p in v]
        off = (rnd.random(), rnd.random())
        rot = m.to_3x3().normalized()
        centre = sum(w, Vector()) / len(w)
        verts += w
        for q in f:
            a, b, c = (v[i] for i in q)
            n = (b - a).cross(c - a)
            ax = max(range(3), key=lambda k: abs(n[k]))
            for i in q:
                p = v[i]
                uvs.append((off[0] + (p[(ax + 1) % 3]) / tile, off[1] + (p[(ax + 2) % 3]) / tile))
                z = w[i].z
                cols.append((tone, max(0.0, min(1.0, 1.0 - z / 0.14)), 0.0, 1.0))
            faces.append([i + base for i in q])
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    uv = me.uv_layers.new(name="UVMap")
    uv.data.foreach_set("uv", np.array(uvs, np.float32).ravel())
    col = me.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
    col.data.foreach_set("color", np.array(cols, np.float32).ravel())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.use_auto_smooth, me.auto_smooth_angle = True, math.radians(38)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    me.materials.append(MATS[slot])
    me.validate()
    return ob


def at(x, y, z, yaw=0.0, tilt=0.12):
    return Matrix.Translation((x, y, z)) @ Euler((rnd.gauss(0, tilt), rnd.gauss(0, tilt), yaw)).to_matrix().to_4x4()


def kerb(name, holes):
    """4 m of the old edging: rough blocks set on edge, sunk, some leaning, some gone."""
    out, x = [], -2.0
    while x < 1.95:
        w = rnd.uniform(0.26, 0.46)
        if rnd.random() > holes:
            lean = 0.10 if rnd.random() < 0.75 else 0.40
            s = stone((w / 2 * 1.10, rnd.uniform(0.11, 0.17), rnd.uniform(0.19, 0.27)), 10, 2, 0.08)
            out.append((*s, at(x + w / 2, rnd.gauss(0, 0.035), rnd.uniform(-0.09, 0.0), rnd.gauss(0, 0.09), lean), rnd.uniform(0.3, 1.0)))
        x += w + rnd.uniform(0.01, 0.05)
    for _ in range(9):
        r = rnd.uniform(0.04, 0.11)
        out.append((*stone((r, r * 0.8, r * 0.6), 7, 1), at(rnd.uniform(-2, 2), rnd.gauss(0, 0.40), r * 0.15, rnd.uniform(0, 6), 0.4), rnd.uniform(0.2, 1.0)))
    return build(name, out, 2.0, "Gravel")


def scatter(name, n, spread, sizes, slot, tile, flat=0.6, cuts=7, pile=0.0):
    out = []
    for _ in range(n):
        r = sizes[0] * (sizes[1] / sizes[0]) ** (rnd.random() ** 2.0)
        a, d = rnd.uniform(0, 6.283), abs(rnd.gauss(0, 0.45))
        x, y = math.cos(a) * d * spread[0], math.sin(a) * d * spread[1]
        z = r * flat * 0.3 + pile * max(0.0, 1.0 - d / 0.9)
        out.append((*stone((r, r * rnd.uniform(0.6, 0.95), r * flat), cuts, 1 if r < 0.12 else 2 if r < 0.5 else 3), at(x, y, z, rnd.uniform(0, 6.3), 0.35), rnd.uniform(0.15, 1.0)))
    return build(name, out, tile, slot)


def heap(name):
    """Road-mender's heap: broken stone tipped beside the road, one side dug away."""
    out = []
    core, faces = stone((1.10, 0.74, 0.27), 5, 4, 0.22, 0.6)
    out.append((core, faces, Matrix.Translation((0, 0, -0.10)), 0.35))
    for _ in range(300):
        a, d = rnd.uniform(0, 6.283), rnd.random() ** 0.6 * 1.05
        x, y = math.cos(a) * d * 1.6, math.sin(a) * d * 1.1
        z = 0.50 * max(0.0, 1.0 - d * d) + 0.02
        r = rnd.uniform(0.06, 0.15)
        out.append((*stone((r, r * 0.85, r * 0.7), 6, 1), at(x, y, z, rnd.uniform(0, 6.3), 0.6), rnd.uniform(0.2, 1.0)))
    return build(name, out, 2.0, "Gravel")


def guard():
    v, f = stone((0.17, 0.15, 0.62), 11, 3, 0.05)
    out = [(v, f, at(0, 0, 0.22, 0.2, 0.07), 0.95)]
    for _ in range(6):
        r = rnd.uniform(0.05, 0.10)
        out.append((*stone((r, r, r * 0.6), 7, 1), at(rnd.gauss(0, 0.28), rnd.gauss(0, 0.28), 0.01, 0, 0.3), rnd.uniform(0.2, 0.7)))
    return build("SM_VEL_GuardStone", out, 2.0, "Gravel")


def milestone():
    import bmesh
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(0.42, 0.26, 1.15), verts=bm.verts)
    bmesh.ops.bevel(bm, geom=list(bm.edges), offset=0.05, segments=2, affect="EDGES", profile=0.6)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges, cuts=2, use_grid_fill=True)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    for v in bm.verts:
        if v.co.z > 0.45:
            v.co.x *= 1.0 - 1.1 * (v.co.z - 0.45)
        v.co *= 1.0 + 0.045 * noise.noise(v.co * 5.0)
    v, f = [x.co.copy() for x in bm.verts], [[x.index for x in q.verts] for q in bm.faces]
    bm.free()
    out = [(v, f, at(0, 0, 0.44, 0, 0.05), 1.0)]
    for x in (-0.3, 0.02, 0.31):
        out.append((*stone((0.18, 0.22, 0.10), 8, 2), at(x, rnd.gauss(0, 0.06), 0.02, rnd.uniform(0, 3), 0.1), 0.5))
    return build("SM_VEL_Milestone", out, 2.0, "Gravel")


bpy.ops.wm.read_factory_settings(use_empty=True)
MATS = {}
for slot in ("Gravel", "Slate"):
    m = bpy.data.materials.new("M_" + slot)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    img = nt.nodes.new("ShaderNodeTexImage")
    img.image = bpy.data.images.load("V:/RR_Velbert/terrain/texsrc/T_VEL_Rock_D.png")
    vc = nt.nodes.new("ShaderNodeVertexColor")
    vc.layer_name = "Col"
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.blend_type, mix.inputs[0].default_value = "MULTIPLY", 1.0
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color, ramp.color_ramp.elements[1].color = (0.7, 0.66, 0.6, 1), (2.2, 2.1, 1.9, 1)
    nt.links.new(vc.outputs[0], sep.inputs[0])
    nt.links.new(sep.outputs[0], ramp.inputs[0])
    nt.links.new(img.outputs[0], mix.inputs[1])
    nt.links.new(ramp.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], b.inputs["Base Color"])
    MATS[slot] = m
made = [kerb("SM_VEL_Kerb_A", 0.06), kerb("SM_VEL_Kerb_B", 0.22), kerb("SM_VEL_Kerb_C", 0.55),
        scatter("SM_VEL_Verge_A", 34, (2.0, 0.8), (0.05, 0.26), "Gravel", 2.0), scatter("SM_VEL_Verge_B", 26, (1.6, 1.1), (0.05, 0.34), "Gravel", 2.0),
        heap("SM_VEL_StoneHeap"), guard(), milestone(),
        scatter("SM_VEL_Scree_A", 46, (3.0, 1.9), (0.08, 0.55), "Slate", 2.0, 0.30, 6, 0.18), scatter("SM_VEL_Scree_B", 34, (2.2, 2.2), (0.08, 0.75), "Slate", 2.0, 0.34, 6, 0.25),
        scatter("SM_VEL_Block_A", 7, (1.5, 1.0), (0.45, 1.25), "Slate", 2.0, 0.72, 9, 0.35), scatter("SM_VEL_Block_B", 5, (1.2, 0.9), (0.55, 1.5), "Slate", 2.0, 0.66, 9, 0.3)]
for ob in made:
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=OUT + ob.name + ".fbx", use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE", use_tspace=True, axis_forward="-Y", axis_up="Z", colors_type="LINEAR",
                             global_scale=1.0, apply_unit_scale=True, bake_anim=False)
    print("MESH", ob.name, len(ob.data.polygons), [round(v, 2) for v in ob.dimensions])
for k, ob in enumerate(made):
    ob.location = ((k // 4) * -4.2 + 4.2, (k % 4) * 5.0 - 7.5, 0)
bpy.ops.wm.save_as_mainfile(filepath="V:/RR_Velbert/blender/terrain/stones.blend")
bpy.ops.mesh.primitive_plane_add(size=80)
g = bpy.data.materials.new("g"); g.use_nodes = True
g.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.06, 0.05, 0.04, 1)
bpy.context.object.data.materials.append(g)
import light_rig
light_rig.night(); light_rig.camera((0, 0, 0), 15, 50, 0)
s = bpy.context.scene
s.render.engine, s.render.resolution_x, s.render.resolution_y = "BLENDER_EEVEE", 1280, 720
s.render.filepath = "V:/RR_Velbert/terrain/r1/stones.png"
bpy.ops.render.render(write_still=True)
