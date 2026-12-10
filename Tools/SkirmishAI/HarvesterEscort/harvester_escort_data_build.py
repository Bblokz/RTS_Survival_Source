"""Skirmish harvester escorts: creates DA_SkirmishHarvesterEscorts (USkirmishHarvesterEscortData), headless.

Asset: /Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishHarvesterEscorts, read by
USkirmishHarvesterEscortComponent on ASkirmishEnemyController. Lists picked by the owner (2026-12-09); Brutal is
also Ironman's list. The T-50 is not in the game yet: add Tank_T50 to Normal, Hard and Brutal once it exists.
Run in a throwaway DebugGame editor on a DLL that has the class (run_harvester_escort_data_build.sh):
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi
An existing asset is left as it is (hand tuning survives a rerun) unless HARVESTER_ESCORT_OVERWRITE_LISTS=1.
Log: Saved/SkirmishAI/harvester_escort_build.log (RTS_HARVESTER_ESCORT_BUILD lines in the editor log).
"""
import os

import unreal

LOG_PATH = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/harvester_escort_build.log'
os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
_LOG = open(LOG_PATH, 'a', encoding='utf-8')


def log(msg):
    unreal.log('RTS_HARVESTER_ESCORT_BUILD ' + msg)
    _LOG.write(msg + '\n')
    _LOG.flush()


EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
DA_FOLDER = '/Game/RTS_Survival/Blueprints/Player/EnemySkirmish'
DA_NAME = 'DA_SkirmishHarvesterEscorts'

# ETankSubtype names (C++), per difficulty property.
LISTS = {
    'new_to_rts': ['Tank_Ba12', 'Tank_BT7', 'Tank_T26'],
    'normal': ['Tank_BT7', 'Tank_T70', 'Tank_SU_76'],
    'hard': ['Tank_SU_76', 'Tank_T34_AA'],
    'brutal': ['Tank_T34_76', 'Tank_T34E', 'Tank_T34_AA'],
}


def norm(name):
    return name.replace('_', '').upper()


def subtype(cpp_name):
    wanted = norm(cpp_name)
    for attr in dir(unreal.TankSubtype):
        if norm(attr) == wanted:
            return getattr(unreal.TankSubtype, attr)
    raise RuntimeError('no unreal.TankSubtype for ' + cpp_name)


def main():
    path = DA_FOLDER + '/' + DA_NAME
    overwrite = os.environ.get('HARVESTER_ESCORT_OVERWRITE_LISTS') == '1'
    if EAL.does_asset_exist(path):
        asset = unreal.load_asset(path)
        if not overwrite:
            log('DA exists, kept: ' + path)
            for prop in LISTS:
                log('  %s = %s' % (prop, [str(v) for v in asset.get_editor_property(prop)]))
            return
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', unreal.SkirmishHarvesterEscortData)
        asset = TOOLS.create_asset(DA_NAME, DA_FOLDER, unreal.SkirmishHarvesterEscortData, factory)
        if asset is None:
            raise RuntimeError('could not create ' + path)
    for prop, names in LISTS.items():
        asset.set_editor_property(prop, [subtype(n) for n in names])
        log('  %s = %s' % (prop, [str(v) for v in asset.get_editor_property(prop)]))
    log('DA saved=%s %s' % (EAL.save_loaded_asset(asset, False), path))


try:
    main()
    log('DONE')
except Exception as error:  # noqa: BLE001 - report every failure into the log
    log('FAILED ' + repr(error))
    raise
