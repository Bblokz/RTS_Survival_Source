"""Blender headless: dumps the Flak 88 FBX as triangles with UV, position, normal and dominant bone per triangle,
so camo can be painted in 3D and baked into the gun's own UV layout.
Run: blender.exe -b --factory-startup -P dump_mesh_parts.py -- <in.fbx> <out.npz>"""
import sys
import bpy
import numpy as np

source, target = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=source)
mesh_object = next(o for o in bpy.data.objects if o.type == "MESH")
mesh_object.data.calc_loop_triangles()
world = mesh_object.matrix_world
mesh = mesh_object.data
uv_layer = mesh.uv_layers.active.data
group_names = [g.name for g in mesh_object.vertex_groups]
dominant = []
for vertex in mesh.vertices:
    best = max(vertex.groups, key=lambda g: g.weight, default=None)
    dominant.append(best.group if best else -1)
positions, uvs, normals, bones, materials = [], [], [], [], []
for triangle in mesh.loop_triangles:
    positions.append([list(world @ mesh.vertices[v].co) for v in triangle.vertices])
    uvs.append([list(uv_layer[l].uv) for l in triangle.loops])
    normals.append(list((world.to_3x3() @ triangle.normal).normalized()))
    votes = [dominant[v] for v in triangle.vertices]
    bones.append(max(set(votes), key=votes.count))
    materials.append(triangle.material_index)
np.savez(target, positions=np.array(positions, np.float32), uvs=np.array(uvs, np.float32),
         normals=np.array(normals, np.float32), bones=np.array(bones), materials=np.array(materials),
         bone_names=np.array(group_names), material_names=np.array([m.name if m else "" for m in mesh.materials]))
print("DUMP", len(positions), group_names, [m.name if m else "" for m in mesh.materials])
