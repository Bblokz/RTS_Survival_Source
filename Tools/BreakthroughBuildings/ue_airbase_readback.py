"""Reads the imported Breakthrough Airbase back from disk and compares it with the Blender side (headless, read-only)."""
import json

import unreal

TOOLS_DIR = 'D:/UE5Projects/RTS_Survival/Source/Tools/BreakthroughBuildings/'
HOME = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughAirbase'
MESH, DOME = HOME + '/Mesh', HOME + '/Dome'
MESHES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
ANIM = unreal.AnimationLibrary


def log(*parts):
    unreal.log('RESULT ' + ' '.join(str(p) for p in parts))


def tried(f):
    try:
        return f()
    except Exception as e:
        return 'ERR ' + str(e)[:120]


for name in ('SM_BF_Airbase', 'SM_BF_Airbase_Bombs', 'SM_BF_Airbase_FieldSupply', 'SM_BF_Airbase_Lamps', 'SM_BF_Airbase_Preview'):
    m = unreal.load_asset(f'{MESH}/{name}')
    b = m.get_bounding_box()
    body = m.get_editor_property('body_setup')
    hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
    log(name, 'tris', m.get_num_triangles(0), 'hulls', hulls, 'uv', MESHES.get_num_uv_channels(m, 0), 'box', [round(v) for v in b.min.to_tuple() + b.max.to_tuple()],
        [(str(s.get_editor_property('material_slot_name')), m.get_material(i).get_name()) for i, s in enumerate(m.get_editor_property('static_materials'))])
main = unreal.load_asset(MESH + '/SM_BF_Airbase')
rows, bad = json.loads(open(TOOLS_DIR + 'SM_BF_Airbase_Sockets.json', encoding='utf-8').read()), []
for name, row in rows.items():
    s = main.find_socket(name)
    ok = s and max(abs(a - b) for a, b in zip(s.get_editor_property('relative_location').to_tuple(), row['location_cm'])) < 1
    r = s.get_editor_property('relative_rotation') if s else None
    if not ok or abs(r.pitch) > 0.1 or abs(r.roll) > 0.1 or abs((r.yaw - row['yaw'] + 180) % 360 - 180) > 0.1:
        bad.append(name)
log('sockets', len(rows), 'wrong', bad, sorted(rows))
sk = unreal.load_asset(DOME + '/SK_BF_Airbase_Dome')
b = sk.get_bounds()
log('dome', 'skeleton', sk.get_editor_property('skeleton').get_name(), 'physics', sk.get_editor_property('physics_asset'), 'origin', [round(v) for v in b.origin.to_tuple()], 'extent', [round(v) for v in b.box_extent.to_tuple()],
    [(str(s.get_editor_property('material_slot_name')), s.get_editor_property('material_interface').get_name()) for s in sk.get_editor_property('materials')])
log('dome vertex colours', tried(lambda: sk.get_editor_property('has_vertex_colors')))
for key in ('Closed', 'Open', 'CloseToOpen', 'OpenToClose'):
    q = unreal.load_asset(f'{DOME}/A_AirbaseDome_{key}')
    n = ANIM.get_num_frames(q)
    ends = []
    for f in (0, n):
        poses = [ANIM.get_bone_pose_for_frame(q, f'Shell_{i + 1}', f, False) for i in range(6)]
        ends.append([(round(2 * unreal.MathLibrary.acos(min(1.0, abs(p.rotation.w))) * 57.29578, 1)) for p in poses] + [[round(v, 1) for v in poses[0].translation.to_tuple()]])
    log(key, 'length', round(q.get_play_length(), 4), 'frames', n, 'skeleton', q.get_editor_property('skeleton').get_name(), 'shell degrees and pivot, first/last', ends)
for key in ('CloseToOpen', 'OpenToClose'):
    m = unreal.load_asset(f'{DOME}/AM_AirbaseDome_{key}')
    log('montage', key, 'length', round(m.get_play_length(), 4), 'slots', tried(lambda: [str(n) for n in ANIM.get_montage_slot_names(m)]),
        'blend', m.get_editor_property('blend_in').get_editor_property('blend_time'), m.get_editor_property('blend_out').get_editor_property('blend_time'), 'skeleton', m.get_editor_property('skeleton').get_name())
for path in (DOME + '/M_BF_Airbase_Steel', DOME + '/M_BF_TeamPaint_Skeletal', MESH + '/M_BF_Airbase_Glass'):
    t = unreal.load_asset(path)
    log(path.split('/')[-1], 'skeletal usage', t.get_editor_property('used_with_skeletal_mesh') if t else None, 'textures', [x.get_name() for x in unreal.MaterialEditingLibrary.get_used_textures(t)] if t else None)
log('assets', sorted(p.split('.')[0].split('/')[-1] for p in unreal.EditorAssetLibrary.list_assets(HOME, recursive=True)))
log('READBACK_DONE')

# materials: are the outputs still wired after the reload, and does the same texture query say anything about a known good material
for path in (DOME + '/M_BF_Airbase_Steel', MESH + '/M_BF_Airbase_Glass', '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/M_BF_TeamPaint'):
    m = unreal.load_asset(path)
    wired = {p: type(unreal.MaterialEditingLibrary.get_material_property_input_node(m, getattr(unreal.MaterialProperty, 'MP_' + p))).__name__ for p in ('BASE_COLOR', 'METALLIC', 'ROUGHNESS', 'NORMAL')}
    unreal.log('RESULT wired %s %s expressions %d textures %d' % (m.get_name(), wired, unreal.MaterialEditingLibrary.get_num_material_expressions(m), len(unreal.MaterialEditingLibrary.get_used_textures(m))))
for path in (MESH + '/MI_BF_Airbase_Concrete', MESH + '/MI_BF_Airbase_Ochre'):
    m = unreal.load_asset(path)
    unreal.log('RESULT instance %s parent %s scalars %s textures %s vectors %d' % (m.get_name(), m.get_editor_property('parent').get_name(),
               [(str(x.get_editor_property('parameter_info').get_editor_property('name')), round(x.get_editor_property('parameter_value'), 3)) for x in m.get_editor_property('scalar_parameter_values')],
               [x.get_editor_property('parameter_value').get_name() for x in m.get_editor_property('texture_parameter_values')], len(m.get_editor_property('vector_parameter_values'))))
sk = unreal.load_asset(DOME + '/SK_BF_Airbase_Dome')
unreal.log('RESULT dome vertices %d' % unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).get_num_verts(sk, 0))
abp = unreal.load_asset(DOME + '/ABP_BF_AirbaseDome')
cdo = unreal.get_default_object(abp.generated_class())
unreal.log('RESULT ABP reloaded skeleton %s %s' % (abp.get_editor_property('target_skeleton').get_name(), {p: [x.get_name() if x else None for x in cdo.get_editor_property(p)] for p in (
    'open_anim_sequence_for_sockets', 'closed_anim_sequence_for_sockets', 'current_anim_sequences_for_sockets', 'closed_to_open_montages_for_sockets', 'open_to_closed_montages_for_sockets')}))
unreal.log('RESULT RELOAD_DONE')
