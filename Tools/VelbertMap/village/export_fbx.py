"""All pieces -> FBX with UCX hulls + pieces.json. Blender5.0.exe -b --factory-startup --python export_fbx.py -- [KEYS,with,commas]"""
import json
import os
import sys

import bpy

sys.dont_write_bytecode = True
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/village')
import camp  # noqa: E402
import houses  # noqa: E402
import mast  # noqa: E402
import places  # noqa: E402
import props  # noqa: E402
import tall  # noqa: E402
import vellib as L  # noqa: E402

OUT = 'V:/RR_Velbert/blender/village/FBX/'
ALL = {**{k: houses for k in houses.HOUSES}, **{'Remnant_' + k: houses for k in houses.REMNANTS}, **{k: props for k in props.PROPS}, **{k: mast for k in mast.PIECES}, **{k: places for k in places.PLACES}, **{k: camp for k in camp.PIECES}, **{k: tall for k in tall.PIECES}}
arg = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
keys = arg[0].split(',') if arg else list(ALL)
path = OUT + 'pieces.json'
info = json.load(open(path)) if arg and os.path.exists(path) else {}
sc = bpy.context.scene
sc.unit_settings.scale_length = .01
for k in keys:
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    ob, hulls, i = L.finish(ALL[k].make(k))
    for m in ob.data.materials:                                                    # names only: the textures belong to the Unreal material
        m.use_nodes = False
    bpy.ops.object.select_all(action='DESELECT')
    for o in [ob] + hulls:
        o.hide_render = False
        o.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=OUT + ob.name + '.fbx', use_selection=True, object_types={'MESH'}, mesh_smooth_type='FACE', use_tspace=True, colors_type='LINEAR', axis_forward='X', axis_up='Z',
                             global_scale=1.0, apply_unit_scale=True, apply_scale_options='FBX_SCALE_NONE', bake_space_transform=False, add_leaf_bones=False, bake_anim=False, path_mode='STRIP')
    info[k] = dict(i, mesh=ob.name)
    print('PIECE', k, i['tris'], len(hulls), i['bounds'], flush=True)
json.dump(info, open(path, 'w'), indent=1)
print('TOTAL', len(info), sum(v['tris'] for v in info.values()))
