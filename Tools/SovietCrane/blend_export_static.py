"""Static meshes of the existing Soviet crane (SM_SovietCrane_Rigged.blend), at the rest pose.
SM_RusConstructionCrane       the whole crane: construction mesh, placement preview, collision
SM_RusConstructionCrane_Base  only the faces skinned to root_static (the camo concrete pedestal): the built mesh under
                              the animated SK_SovietCrane, which carries the moving parts
Run: blender.exe -b <SM_SovietCrane_Rigged.blend> --python blend_export_static.py -- <out_dir>"""
import sys
import bmesh
import bpy

OUT = sys.argv[sys.argv.index('--') + 1]
arm = bpy.data.objects['SK_SovietCrane_Armature']
src = bpy.data.objects['SM_SovietCrane_Rigged']
if arm.animation_data:
    arm.animation_data.action = None
for track in (arm.animation_data.nla_tracks if arm.animation_data else []):
    track.mute = True
arm.data.pose_position = 'REST'
bpy.context.view_layer.update()


def make_static(name):
    deps = bpy.context.evaluated_depsgraph_get()
    mesh = bpy.data.meshes.new_from_object(src.evaluated_get(deps), preserve_all_data_layers=True, depsgraph=deps)
    obj = bpy.data.objects.new(name, mesh)
    obj.matrix_world = src.matrix_world.copy()
    bpy.context.scene.collection.objects.link(obj)
    return obj


def keep_only_root(obj):
    root = src.vertex_groups['root_static'].index
    moving = set()
    for v in src.data.vertices:
        for g in v.groups:
            if g.group != root and g.weight > 0.001:
                moving.add(v.index)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.verts.ensure_lookup_table()
    doomed = [f for f in bm.faces if any(v.index in moving for v in f.verts)]
    bmesh.ops.delete(bm, geom=doomed, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(obj.data)
    bm.free()
    print('EXPORT base faces kept', len(obj.data.polygons), 'removed', len(doomed))


def export(obj, path):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'MESH'}, apply_unit_scale=True,
                             apply_scale_options='FBX_SCALE_NONE', mesh_smooth_type='FACE', axis_forward='X',
                             axis_up='Z', use_mesh_modifiers=False, bake_space_transform=False, add_leaf_bones=False)
    print('EXPORT', path, tuple(round(v, 1) for v in obj.dimensions), len(obj.data.polygons))


full = make_static('SM_RusConstructionCrane')
export(full, OUT + '/SM_RusConstructionCrane.fbx')
base = make_static('SM_RusConstructionCrane_Base')
keep_only_root(base)
export(base, OUT + '/SM_RusConstructionCrane_Base.fbx')
