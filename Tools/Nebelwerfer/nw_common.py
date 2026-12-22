"""Shared names and helpers of the Nebelwerfer editor scripts (run headless through ue.sh)."""
import json
import os
import time

import unreal

PROJECT = 'D:/UE5Projects/RTS_Survival/'
EXPORT = 'D:/Blender/BlenderProjects/BlenderTanks/(KADO-3D)/(EXPORTS)/Nebelwerfer41'
TW = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons'
ROOT = TW + '/Nebelwerfer41'
MESH = ROOT + '/Mesh/SK_TW_Nebelwerfer'
SKELETON = MESH + '_Skeleton'
ROCKET = ROOT + '/Mesh/SM_Nebelwerfer_Rocket'
WRECK_MESH = ROOT + '/Mesh/SM_Nebelwerfer_Destroyed'
MATERIALS = ROOT + '/Materials'
AO = ROOT + '/WeaponAnims/AO_Nebelwerfer'
ANIM_BP = ROOT + '/AnimBp_TW_Nebelwerfer'
GUN = ROOT + '/BP_TW_Nebelwerfer'
SQUAD = ROOT + '/Ger_SquadTW_Nebelwerfer'
WRECK = ROOT + '/DestroyedTW_Nebelwerfer'
ML20 = TW + '/Soviet/ML20_152MM'
SUBTYPE = 'Squad_Ger_Nebelwerfer'
LAUNCH_CUE = '/Game/RTS_Survival/Sounds/WeaponSounds/Rockets/Nebelwerfer150mm/S_FireWeapon_Nebelwerfer150mm'

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
BFL = unreal.SubobjectDataBlueprintFunctionLibrary
FAILURES = []


def log(*parts):
    unreal.log_warning('NW_ ' + ' '.join(str(p) for p in parts))


def fail(*parts):
    FAILURES.append(' '.join(str(p) for p in parts))
    log('FAILURE', *parts)


def finish(name):
    log(name, 'DONE OK' if not FAILURES else 'DONE WITH FAILURES: ' + ' | '.join(FAILURES))


def disk_path(asset_path):
    return PROJECT + 'Content/' + asset_path[len('/Game/'):] + '.uasset'


def save(path, retries=6):
    """Saves and proves the file changed on disk; another process holding the package fails without raising."""
    file_path = disk_path(path)
    for _ in range(retries):
        before = os.stat(file_path).st_mtime_ns if os.path.exists(file_path) else 0
        EAL.save_asset(path, only_if_is_dirty=False)
        if os.path.exists(file_path) and os.stat(file_path).st_mtime_ns > before:
            return True
        time.sleep(5)
    fail('save', path)
    return False


def uecp(category, action, must=True, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        data = json.loads(raw, strict=False)
    except ValueError:
        data = {'raw': raw}
    if must and isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(params)[:300], raw[:700]))
    return data


def duplicate(source, target):
    if not EAL.does_asset_exist(target):
        if EAL.duplicate_asset(source, target) is None:
            raise RuntimeError('duplicate failed ' + target)
        log('duplicated', source.split('/')[-1], '->', target.split('/')[-1])
    return unreal.load_asset(target)


def components(bp):
    """Editable templates by name: inherited ones resolve to this Blueprint's own override."""
    found = {}
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = BFL.get_object_for_blueprint(BFL.get_data(handle), bp)
        if obj is not None:
            found[obj.get_name().replace('_GEN_VARIABLE', '')] = obj
    return found


def enum_member(enum_type, name):
    wanted = name.replace('_', '').lower()
    for member in dir(enum_type):
        if member.replace('_', '').lower() == wanted:
            return getattr(enum_type, member)
    raise KeyError(name)


def cdo_of(bp):
    return unreal.get_default_object(bp.generated_class())


def compile_bp(path):
    result = uecp('blueprint', 'compile_blueprint', blueprint_path=path)
    log('compile', path.split('/')[-1], 'errors', result.get('error_count'), 'warnings', result.get('warning_count'))
    if result.get('error_count'):
        fail('compile', path, json.dumps(result)[:900])
    return not result.get('error_count')


def graph(path, name='EventGraph'):
    return uecp('blueprint', 'get_blueprint_graph', blueprint_path=path, graph_name=name, detail='full',
                include_unconnected_pins=True, max_nodes=200)['nodes']
