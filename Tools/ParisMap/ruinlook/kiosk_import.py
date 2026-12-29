"""Roof picture of the burnt kiosk: one new FBX over the live mesh, UVs only. Everything the map and the game rely on is compared before the save; a difference = no save.
  STEP=import   (called by kiosk_live.sh)      STEP=check   fresh process: compares the saved mesh with the table of before, compiles its Blueprint in memory, saves nothing"""
import hashlib
import json
import os
import sys

import unreal

R = 'D:/UE5Projects/RTS_Survival/'
sys.path.insert(0, R + 'Source/Tools/ParisMap/ruinlook')
from look_meshes import fbx  # noqa: E402

NAME, HOME = 'SM_Paris_Kiosk_Burnt', '/Game/RTS_Survival/Blueprints/Environment/Paris/Streets'
SRC = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisStreets/FBX/' + NAME + '.fbx'
TABLE, TAG = R + 'Saved/Paris/ruins2/look/kiosk/before.json', 'ParisSourceSha1'       # the tag of streets_import.py
EAL, SMS = unreal.EditorAssetLibrary, unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
xyz = lambda v: [round(v.x, 1), round(v.y, 1), round(v.z, 1)]  # noqa: E731


def say(*a):
    unreal.log_warning('RUINLOOK KIOSK ' + ' '.join(map(str, a)))


def facts(m):
    b, body = m.get_bounding_box(), m.get_editor_property('body_setup')
    geom, inst = body.get_editor_property('agg_geom'), body.get_editor_property('default_instance')
    return dict(bounds=xyz(b.min) + xyz(b.max), slots=[[str(s.material_slot_name), s.material_interface.get_path_name()] for s in m.static_materials],
                hulls=len(geom.get_editor_property('convex_elems')), boxes=len(geom.get_editor_property('box_elems')), profile=str(inst.get_editor_property('collision_profile_name')),
                trace=str(body.get_editor_property('collision_trace_flag')), nav=bool(m.get_editor_property('has_navigation_data')), nanite=bool(m.get_editor_property('nanite_settings').enabled),
                lightmap=[m.get_editor_property('light_map_coordinate_index'), m.get_editor_property('light_map_resolution')], screens=[round(x, 3) for x in SMS.get_lod_screen_sizes(m)],
                sockets=sorted([str(s.socket_name), xyz(s.relative_location), round(s.relative_rotation.yaw, 1), xyz(s.relative_scale)] for s in m.get_sockets_by_tag('')),
                tris=[m.get_num_triangles(i) for i in range(m.get_num_lods())])


def faults(old, new):
    bad = ['%s %s -> %s' % (k, old[k], new[k]) for k in old if k not in ('tris', 'bounds') and old[k] != new[k]]
    if max(abs(a - b) for a, b in zip(old['bounds'], new['bounds'])) > .1:
        bad.append('bounds %s -> %s' % (old['bounds'], new['bounds']))
    a, b = old['tris'], new['tris']         # LOD 0 exactly; the smaller ones come from Unreal's reduction, which also looks at UVs
    if len(a) != len(b) or a[0] != b[0] or any(q < 1 or abs(p - q) > .1 * p for p, q in zip(a, b)):
        bad.append('triangles %s -> %s' % (a, b))
    return bad


def do_import():
    path = HOME + '/Meshes/' + NAME
    open(R + 'Content' + path[len('/Game'):] + '.uasset', 'r+b').close()      # held by another process: stops here
    mesh = unreal.load_asset(path)
    old = facts(mesh)
    json.dump(old, open(TABLE, 'w'), indent=1)
    mesh = fbx(SRC, HOME + '/Meshes', NAME)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.enabled = old['nanite']
    mesh.set_editor_property('nanite_settings', nanite)
    options, steps = unreal.StaticMeshReductionOptions(), []
    options.auto_compute_lod_screen_size = False
    for share, screen in ((1.0, 1.0), (0.5, 0.08)):        # as streets_import.lods_for
        s = unreal.StaticMeshReductionSettings()
        s.percent_triangles, s.screen_size = share, screen
        steps.append(s)
    options.reduction_settings = steps
    SMS.set_lods(mesh, options)
    mesh.set_material(0, unreal.load_asset(old['slots'][0][1]))
    mesh.set_editor_property('light_map_coordinate_index', old['lightmap'][0])
    EAL.set_metadata_tag(mesh, TAG, hashlib.sha1(open(SRC, 'rb').read()).hexdigest())
    SMS.set_lod_screen_sizes(mesh, old['screens'])         # last: every property set above rebuilds the mesh, and a fresh build shows 0 until the next load
    new = facts(mesh)
    bad = faults(old, new)
    say('before', old)
    say('after ', new)
    if bad:
        return say('NOT SAVED, differences:', bad)
    mesh.modify()
    say('SAVED' if EAL.save_loaded_asset(mesh, False) else 'NOT SAVED, the save failed')


def check():
    mesh = unreal.load_asset(HOME + '/Meshes/' + NAME)
    bad = faults(json.load(open(TABLE)), facts(mesh))
    if str(EAL.get_metadata_tag(mesh, TAG)) != hashlib.sha1(open(SRC, 'rb').read()).hexdigest():
        bad.append('source hash')
    bp = unreal.load_asset(HOME + '/BP_Paris_Kiosk_Burnt')
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    if bp.generated_class() is None:
        bad.append('Blueprint does not compile')
    say('CHECK', 'OK' if not bad else 'FAULTS %s' % bad)


do_import() if os.environ.get('STEP') == 'import' else check()
