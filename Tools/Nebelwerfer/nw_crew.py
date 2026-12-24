"""Crew animations of the Nebelwerfer: rocket crate mesh, the Blender clips with their prop windows, montage assignment on
AnimBp_SquadUnit (gunner, loaders, deploy/pack) and the crew posts of the gun. Clips: InfantryAnimations/TeamWeaponCrew/C_Nebelwerfer.
Uses TeamWeaponCrew/ue_import_crew_clips.py and ue_assign_crew_overrides.py. Run: ue.sh nw_crew.py"""
import json
import os
import re
import sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
import unreal
from nw_common import *  # noqa: E402,F403

CLIPS = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/InfantryAnimations/TeamWeaponCrew/C_Nebelwerfer/Out'
TOOLS = PROJECT + 'Source/Tools/TeamWeaponCrew/'
SQUAD_ANIM = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimBp_SquadUnit'
ANIMS = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/'
FOLDER = 'Crew/Nebelwerfer'
CRATE = ROOT + '/Mesh/SM_Nebelwerfer_Crate'
WOOD = '/Game/RTS_Survival/StarterContent/Materials/M_Wood_Pine'
PROPS = {'ik_hand_gun': {'mesh': ROCKET}, 'ik_hand_l': {'mesh': CRATE}}
NAMES = ['Loader', 'Loader_L', 'Loader_Idle', 'Loader_L_Idle', 'Gunner', 'Deploy_R', 'Deploy_L', 'Pack_R', 'Pack_L']
# Unreal gun space, +Y right; the generator's table in C_Nebelwerfer is the source.
POSTS = json.load(open(PROJECT + 'Source/Tools/Nebelwerfer/crew_posts.json'))


def crate():
    options = unreal.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    options.import_mesh, options.import_as_skeletal, options.import_materials, options.import_textures = True, False, False, False
    options.static_mesh_import_data.set_editor_property('combine_meshes', True)
    options.static_mesh_import_data.set_editor_property('auto_generate_collision', False)
    task = unreal.AssetImportTask()
    task.filename = CLIPS + '/SM_Nebelwerfer_Crate.fbx'
    task.destination_path, task.destination_name = CRATE.rsplit('/', 1)
    task.automated = task.replace_existing = True
    task.save = False
    task.options = options
    AT.import_asset_tasks([task])
    mesh = unreal.load_asset(CRATE)
    size = mesh.get_bounds().box_extent
    if not 50 < size.x < 90:
        raise RuntimeError('crate has the wrong size ' + mesh.get_bounds().export_text())
    for index, slot in enumerate(mesh.static_materials):
        name = str(slot.material_slot_name)
        mesh.set_material(index, unreal.load_asset(MATERIALS + '/MI_Nebelwerfer_Rocket' if 'Rocket' in name else WOOD))
    log('crate', size.to_tuple(), 'tris', mesh.get_num_triangles(0), [str(s.material_slot_name) for s in mesh.static_materials])
    save(CRATE)


def run_tool(name, env, value):
    path = PROJECT + 'Saved/Nebelwerfer/' + env.lower() + '.json'
    json.dump(value, open(path, 'w'), indent=1)
    os.environ[env] = path
    code = open(TOOLS + name, encoding='utf-8').read()
    exec(compile(code, name, 'exec'), {'__name__': '__main__', '__file__': TOOLS + name})


def clips():
    run_tool('ue_import_crew_clips.py', 'TWCREW_MANIFEST', {'clips': [
        {'fbx': '%s/AN_TW_NbW_%s.FBX' % (CLIPS, n), 'folder': FOLDER, 'montage': 'Montage_TW_NbW_' + n, 'props': PROPS} for n in NAMES]})
    for name in NAMES:
        for path in (ANIMS + FOLDER + '/AN_TW_NbW_' + name, ANIMS + FOLDER + '/Montage_TW_NbW_' + name):
            save(path)


def assign():
    m = FOLDER + '/Montage_TW_NbW_'
    file_path = disk_path(SQUAD_ANIM)
    before = os.stat(file_path).st_mtime_ns
    run_tool('ue_assign_crew_overrides.py', 'TWCREW_ASSIGN', {'overrides': [
        {'role': 'loader', 'subtypes': [SUBTYPE], 'montage': m + 'Loader', 'left': m + 'Loader_L', 'idle': m + 'Loader_Idle',
         'left_idle': m + 'Loader_L_Idle', 'react': True},
        {'role': 'gunner', 'subtypes': [SUBTYPE], 'montage': m + 'Gunner', 'react': False}]})
    bp = unreal.load_asset(SQUAD_ANIM)
    cdo = cdo_of(bp)
    moves = cdo.get_editor_property('team_weapon_crew_transition_montages')
    old = [o.export_text() for o in moves.get_editor_property('overrides')]
    ref = lambda n: "\"/Script/Engine.AnimMontage'%s%s%s.%s'\"" % (ANIMS, m, n, 'Montage_TW_NbW_' + n)
    side = lambda n: '(RightSideMontage=%s,LeftSideMontage=%s)' % (ref(n + '_R'), ref(n + '_L'))
    text = '(SquadSubtypes=(%s),MontageSet=(Deploy=%s,Pack=%s))' % (SUBTYPE, side('Deploy'), side('Pack'))
    new = unreal.TeamWeaponCrewTransitionMontageOverride()
    new.import_text(text)
    kept = []
    for entry in old:
        if SUBTYPE not in entry:
            copy = unreal.TeamWeaponCrewTransitionMontageOverride()
            copy.import_text(entry)
            kept.append(copy)
    moves.set_editor_property('overrides', kept + [new])
    cdo.set_editor_property('team_weapon_crew_transition_montages', moves)
    after = [o.export_text() for o in cdo_of(bp).get_editor_property('team_weapon_crew_transition_montages').get_editor_property('overrides')]
    if after[:-1] != [o for o in old if SUBTYPE not in o] or after[-1].count('NbW') < 4:
        fail('transition overrides', after)
        return
    save(SQUAD_ANIM)
    log('squad anim blueprint saved', os.stat(file_path).st_mtime_ns > before, 'transition rows', len(old), '->', len(after))


def posts():
    bp = unreal.load_asset(GUN)
    bp.modify()

    def apply():
        parts = components(bp)
        for name, (x, y, yaw) in POSTS.items():
            parts[name].set_editor_property('relative_location', unreal.Vector(x, y, 0))
            parts[name].set_editor_property('relative_rotation', unreal.Rotator(0, 0, yaw))
    apply()
    compile_bp(GUN)
    apply()
    save(GUN)
    log('posts', {n: components(bp)[n].get_editor_property('relative_location').to_tuple() for n in POSTS})


only = os.environ.get('NW_STEPS')
for step in (crate, clips, assign, posts):
    if only and step.__name__ not in only.split(','):
        continue
    try:
        step()
    except Exception as error:
        fail(step.__name__, error)
        break
finish('CREW')
