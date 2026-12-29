"""Milestone with the band round its sides turned outwards (props.py, milestone()): import under the same name over the existing mesh, everything else stays. Through run_locked.py ue with cmd.sh:
    MODE=trial   copy of the live mesh in a trial folder, import over the copy, compare, remove the folder. Nothing live is saved.
    MODE=live    the same over the live mesh. Only in the installation window. Needs a passed trial of the same FBX; stops when a program has the file open. The old file lies in village/milestone/old.
    MODE=verify  after live, in a new process: reads only, compares with what the trial wrote down.
Result: V:/RR_Velbert/village/milestone/<mode>.json"""
import hashlib
import json
import os
import sys
import traceback

import unreal

T = 'D:/UE5Projects/RTS_Survival/Source/Tools/'
sys.path[:0] = [T + 'BerlinMap/ruinkit', T + 'WallChunks', T + 'VelbertMap/village']
import cover_build as cb  # noqa: E402
import held  # noqa: E402

EAL, MODE = unreal.EditorAssetLibrary, os.environ.get('MODE', 'trial')
VIL = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/'
NAME, LIVE, TRIAL, OUT = 'SM_VEL_Milestone', VIL + 'Meshes', VIL + 'TrialMilestone', 'V:/RR_Velbert/village/milestone/'
FBX = 'V:/RR_Velbert/blender/village/FBX/' + NAME + '.fbx'
ERR, OUTCOME = [], {}


def facts(path):
    """Everything that may not change, and the part that must."""
    m = unreal.load_asset(path)
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    box, body = m.get_bounding_box(), m.get_editor_property('body_setup')
    hulls = sms.get_simple_collision_count(m), sms.get_convex_collision_count(m)
    out = dict(slots=[[str(s.get_editor_property('material_slot_name')), str(s.get_editor_property('imported_material_slot_name')), s.material_interface.get_path_name() if s.material_interface else None] for s in m.get_editor_property('static_materials')],
               sections=[[sms.get_lod_material_slot(m, l, i) for i in range(m.get_num_sections(l))] for l in range(m.get_num_lods())],
               bounds=[round(v, 1) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)], hulls=list(hulls),
               lods=m.get_num_lods(), triangles=m.get_num_triangles(0), nanite=m.get_editor_property('nanite_settings').enabled, lightmap=m.get_editor_property('light_map_coordinate_index'),
               profile=str(body.get_editor_property('default_instance').get_editor_property('collision_profile_name')), trace=str(body.get_editor_property('collision_trace_flag')), sockets=len(m.get_sockets_by_tag('')))
    # share of triangles that look away from the middle of the stone: the band turned inwards lowers it
    sec = [unreal.ProceduralMeshLibrary.get_section_from_static_mesh(m, 0, i) for i in range(m.get_num_sections(0))]
    c = (box.min + box.max) * .5
    away = area = 0.0
    for verts, tris, normals, *_ in sec:
        for i in range(0, len(tris), 3):
            a, b, d = (verts[tris[i + k]] for k in range(3))
            n = (d - a).cross(b - a)                                              # front of a face in Unreal: clockwise
            s = n.length()
            area += s
            away += s if n.dot((a + b + d) / 3.0 - c) > 0 else 0.0
    return out, round(away / max(area, 1e-6), 3)


def bring_in(folder):
    cb.MODEL, cb.MESHES = 'V:/RR_Velbert/blender/village/', folder
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        cb.import_mesh(NAME)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    m = unreal.load_asset(folder + '/' + NAME)
    old = OUTCOME['before']
    if [str(s.get_editor_property('material_slot_name')) for s in m.get_editor_property('static_materials')] != [s[0] for s in old['slots']]:
        raise RuntimeError('slots changed: %s' % m.get_editor_property('static_materials'))
    for i, s in enumerate(old['slots']):
        m.set_material(i, unreal.load_asset(s[2]))
    nan = m.get_editor_property('nanite_settings')
    nan.enabled = old['nanite']
    m.set_editor_property('nanite_settings', nan)
    m.set_editor_property('light_map_coordinate_index', old['lightmap'])
    m.modify()
    if not EAL.save_loaded_asset(m, False):
        raise RuntimeError('not saved')


def compare(path):
    after, away = facts(path)
    OUTCOME.update(after=after, away_after=away)
    for k, v in OUTCOME['before'].items():
        if after[k] != v:
            ERR.append('%s: %s, before %s' % (k, after[k], v))
    want = json.load(open(OUT + 'share.json'))['new']                          # the same measure on the repaired FBX in Blender (0.613 before the repair); check_winding.py calls that FBX ok
    if abs(away - want) > .01:
        ERR.append('share of the surface that looks outwards %s, in Blender %s' % (away, want))


def run():
    md5 = hashlib.md5(open(FBX, 'rb').read()).hexdigest()
    OUTCOME['fbx'] = md5
    if MODE == 'verify':
        t = json.load(open(OUT + 'trial.json'))
        OUTCOME.update(before=t['before'], away_before=t['away_before'])
        compare(LIVE + '/' + NAME)
        return
    OUTCOME['before'], OUTCOME['away_before'] = facts(LIVE + '/' + NAME)
    if MODE == 'trial':
        if EAL.does_directory_exist(TRIAL):
            raise RuntimeError('trial folder is there already')
        c = EAL.duplicate_asset(LIVE + '/' + NAME, TRIAL + '/' + NAME)
        EAL.save_loaded_asset(c, False)
        bring_in(TRIAL)
        compare(TRIAL + '/' + NAME)
        EAL.delete_directory(TRIAL)
        if any('Village/Meshes' in p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()):
            ERR.append('the live mesh was touched')
    elif MODE == 'live':
        t = json.load(open(OUT + 'trial.json'))
        if t['errors'] or t['fbx'] != md5:
            raise RuntimeError('no passed trial of this FBX')
        if t['before'] != OUTCOME['before']:
            raise RuntimeError('the live mesh is not the one of the trial')
        p = held.pids(['Milestone'])
        if p:
            raise RuntimeError('HELD by %s, nothing changed' % p)
        bring_in(LIVE)
        compare(LIVE + '/' + NAME)


try:
    run()
except Exception:  # noqa: BLE001
    ERR.append(traceback.format_exc())
OUTCOME['errors'] = ERR
json.dump(OUTCOME, open(OUT + MODE + '.json', 'w'), indent=1)
unreal.log_warning('VEL_VIL_STONE %s: looks outwards %s -> %s, %d errors %s' % (MODE, OUTCOME.get('away_before'), OUTCOME.get('away_after'), len(ERR), ERR))
