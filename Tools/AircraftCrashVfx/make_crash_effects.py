"""Builds the aircraft crash's own explosion effects without DitherTemporalAA materials.

Run in a headless editor (-nullrhi works): UnrealEditor-Cmd.exe RTS_Survival.uproject -ExecutePythonScript=<this file>

The shared explosion systems (AA_OptimExplosions, AllExplosions) draw masked sprites through DitherTemporalAA and serve
tanks, mines and buildings too, so they stay untouched. The crash gets copies in SpecialEffects/AircraftCrash whose
sprites use translucent materials. Those are never made by switching a duplicated masked master to translucent: a hidden
UseConstant flag makes such copies draw opaque quads (Source/Docs/VFX/HowitzerImpacts.md). They come from the packs' own
translucent masters or from a copy of the node graph in a new material (ImpactVfx/make_bomb_translucent_materials.py).
The flash, sparks, small fireball and looping smoke are the bomb impacts' materials, so run that script first.
Safe to re-run: existing copies are kept, material swaps and the cook list are idempotent.
"""
import json
import os
import sys

import unreal

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'ImpactVfx'))
import make_bomb_translucent_materials as bomb  # noqa: E402  (only builds anything when run as the main script)

FX = '/Game/RTS_Survival/SpecialEffects'
DEST = f'{FX}/AircraftCrash'
MATS = f'{DEST}/Materials'
BOMB = bomb.DEST
ALL = f'{FX}/AllExplosions/Materials'
OPTIM = f'{FX}/AA_OptimExplosions/Materials'
MSV = '/Game/MsvFx_Niagara_Explosion_Pack_01/Resources/Materials'
BLACKBODY = f'{FX}/Dependencies/Materials/Explosion/blackbody_exp_Mat_Inst'
COOK_LIST = '/Game/RTS_Survival/Blueprints/Aircraft/CrashCollections/DA_AircraftDeathCookReferences'

SYSTEMS = {
    f'{FX}/AA_OptimExplosions/NS_RTS_Explosion_Big_9': 'NS_AircraftCrash_Impact',
    f'{FX}/AA_OptimExplosions/N_RTS_Explosion_Fuel_01': 'NS_AircraftCrash_FuelFireball',
    f'{FX}/AA_OptimExplosions/NS_RTS_Explosion_Medium_3': 'NS_AircraftCrash_Secondary',
    f'{FX}/AA_OptimExplosions/NS_RTS_Explosion_Medium_1': 'NS_AircraftCrash_AirBreakup',
    f'{FX}/AllExplosions/Niagara/Sand/NS_Explosion_Sand_6': 'NS_AircraftCrash_GroundBurst',
    f'{FX}/AllExplosions/TankExpl/NS_LargeTank_OnFire': 'NS_AircraftCrash_GroundFire',
    f'{FX}/ArmyVFX/Niagara/Jet/NS_Jet_Fire_Continuous': 'NS_AircraftCrash_EngineFire',
}
# The other systems multiply their sprite sizes by the component scale AircraftDeathComponent sets. The fuel fireball does
# not: that scale only spreads its sprites, so the same growth (1.1 -> 1.65) is written into its copy.
FUEL_SOURCE = f'{FX}/AA_OptimExplosions/N_RTS_Explosion_Fuel_01'
FUEL_SPRITE_GROWTH = 1.5
FUEL_SIZE_INPUTS = [f'{emitter}.RandomRangeFloat002.{end}' for emitter in ('Ex_CoreBasic', 'Ex_CoreBasic001', 'Ex_Smoke')
                    for end in ('Minimum', 'Maximum')]
FIRE_TWIN = f'{FX}/Dependencies/M5VFXVOL2/Materials/Master/Sequence_Mat'
SOFT_EDGE = bomb.DEPTH_FADE_DISTANCE

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
failures = bomb.failures
bomb.DEST = MATS


def log(text):
    unreal.log(f'RTS_CRASH_VFX {text}')


def check(ok, text):
    if not ok:
        failures.append(text)
        log(f'FAIL {text}')


def object_path(package):
    return f'{package}.{package.split("/")[-1]}'


def copy(source, target):
    """Returns (asset, is_new)."""
    if EAL.does_asset_exist(target):
        return unreal.load_asset(target), False
    asset = EAL.duplicate_asset(source, target)
    if asset is None:
        raise RuntimeError(f'cannot copy {source}')
    return asset, True


def masters():
    """Masked masters without a usable translucent twin: their node graph is copied into a new translucent material."""
    for source, name in ((f'{ALL}/M_Smoke_2', 'M_Crash_SmokeDust'), (f'{ALL}/M_Smoke_Wisp', 'M_Crash_SmokeWisp'),
                         (f'{MSV}/MasterMTL/M_Pyro', 'M_Crash_Pyro'),
                         # Its twin in M5VFXVOL2 lights the smoke per volume: near black from the game camera.
                         (f'{FX}/Dependencies/Materials/Master/blackbody_exp_Mat', 'M_Crash_Fuel')):
        if not EAL.does_asset_exist(f'{MATS}/{name}'):
            bomb.make_master(source, name)


def instance(source, name, parent, scalars=None):
    asset, is_new = copy(source, f'{MATS}/{name}')
    if is_new:
        MEL.set_material_instance_parent(asset, unreal.load_asset(parent))
        for key, value in (scalars or {}).items():
            MEL.set_material_instance_scalar_parameter_value(asset, key, value)
        MEL.update_material_instance(asset)
        EAL.save_loaded_asset(asset, False)
    check(asset.get_base_material().get_editor_property('blend_mode') == unreal.BlendMode.BLEND_TRANSLUCENT, f'{name} translucent')
    log(f'instance {name} -> {asset.get_base_material().get_name()}')


def materials_used():
    yield from (f'{MATS}/{name}' for name in ('M_Crash_SmokeDust', 'M_Crash_SmokeWisp', 'M_Crash_Pyro', 'M_Crash_Fuel'))
    yield from (f'{BOMB}/{name}' for name in ('M_Bomb_Explosion', 'M_Bomb_SmokeWisp', 'M_Bomb_Impact', 'M_Bomb_Glow'))
    yield FIRE_TWIN


def check_pins(package):
    """A wired root pin with UseConstant set ignores its wire; only the text export shows the flag."""
    path = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'crash_vfx_check.t3d')
    task = unreal.AssetExportTask()
    task.object = unreal.load_asset(package)
    task.filename = path
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    task.exporter = unreal.ObjectExporterT3D()
    unreal.Exporter.run_asset_export_task(task)
    with open(path, encoding='utf-8-sig', errors='replace') as handle:
        lines = [line.strip() for line in handle]
    os.remove(path)
    stuck = [line[:60] for line in lines if 'UseConstant=True' in line and 'Expression=' in line]
    wired = any(line.startswith('Opacity=(Expression=') for line in lines)
    dither = any('Dither' in line for line in lines)
    log(f'pins {package}: opacity_wired={wired} stuck={stuck} dither={dither}')
    check(wired and not stuck and not dither, f'{package} root pins')


def saved_file(name):
    return os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), name)


def make_fuel_fireball():
    """Rebuilt from the original every time, so the growth is never applied twice."""
    spec = saved_file('crash_vfx_fuel.json')
    with open(spec, 'w') as handle:
        json.dump({'systems': [{'source': object_path(FUEL_SOURCE), 'target': f'{DEST}/{SYSTEMS[FUEL_SOURCE]}',
                                'scale': [{'name': name, 'factor': FUEL_SPRITE_GROWTH} for name in FUEL_SIZE_INPUTS]}]},
                  handle, indent=1)
    unreal.SystemLibrary.execute_console_command(None, f'RTS.FieldKit.RadixFuelExhaust.Build {spec}')


def main():
    masters()
    instance(f'{OPTIM}/MI_RTS_Explosion_9', 'MI_Crash_Fire_9', FIRE_TWIN, {'Fade_Depth': SOFT_EDGE})
    instance(f'{OPTIM}/MI_RTS_Explosion_1', 'MI_Crash_Fire_1', FIRE_TWIN, {'Fade_Depth': SOFT_EDGE})
    instance(f'{OPTIM}/MI_RTS_Explosion_Small_4', 'MI_Crash_Fireball_Small', f'{BOMB}/M_Bomb_Explosion')
    instance(BLACKBODY, 'MI_Crash_FuelSmoke', f'{MATS}/M_Crash_Fuel')
    instance(f'{BLACKBODY}2', 'MI_Crash_FuelCore', f'{MATS}/M_Crash_Fuel')
    instance(f'{BLACKBODY}3', 'MI_Crash_FuelCore_B', f'{MATS}/M_Crash_Fuel')
    instance(f'{MSV}/InstanceMTL/MI_Pyro_Explosion_01', 'MI_Crash_Pyro', f'{MATS}/M_Crash_Pyro')
    for target in materials_used():
        check_pins(target)
    materials = {
        f'{OPTIM}/M_RTS_Impact_3': f'{BOMB}/M_Bomb_Impact',
        f'{ALL}/MI_Glow_3': f'{BOMB}/MI_Bomb_Glow_3',
        f'{ALL}/M_Smoke_Wisp_2': f'{BOMB}/M_Bomb_SmokeWisp',
        f'{ALL}/M_Smoke_Wisp': f'{MATS}/M_Crash_SmokeWisp',
        f'{ALL}/M_Smoke_2': f'{MATS}/M_Crash_SmokeDust',
        # The same smoke with a fade near the camera, which the RTS camera never gets to.
        f'{FX}/ArmyVFX/Materials/M_Smoke_2': f'{MATS}/M_Crash_SmokeDust',
        f'{OPTIM}/MI_RTS_Explosion_9': f'{MATS}/MI_Crash_Fire_9',
        f'{OPTIM}/MI_RTS_Explosion_1': f'{MATS}/MI_Crash_Fire_1',
        f'{OPTIM}/MI_RTS_Explosion_Small_4': f'{MATS}/MI_Crash_Fireball_Small',
        BLACKBODY: f'{MATS}/MI_Crash_FuelSmoke',
        f'{BLACKBODY}2': f'{MATS}/MI_Crash_FuelCore',
        f'{BLACKBODY}3': f'{MATS}/MI_Crash_FuelCore_B',
        f'{MSV}/InstanceMTL/MI_Pyro_Explosion_01': f'{MATS}/MI_Crash_Pyro',
    }
    for source, name in SYSTEMS.items():
        if source != FUEL_SOURCE:
            copy(source, f'{DEST}/{name}')
    make_fuel_fireball()
    swap = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'crash_vfx_swap.json')
    with open(swap, 'w') as handle:
        json.dump({'systems': [object_path(f'{DEST}/{name}') for name in SYSTEMS.values()],
                   'materials': {object_path(a): object_path(b) for a, b in materials.items()},
                   'sort_swapped_sprites': True, 'dry': False}, handle, indent=1)
    unreal.SystemLibrary.execute_console_command(None, f'RTS.ImpactVfx.SwapMaterials {swap}')
    # C++ finds the systems by path: only this list makes the cook pack them.
    cook = unreal.load_asset(COOK_LIST)
    replaced = [object_path(source) for source in SYSTEMS]
    listed = [entry for entry in cook.get_editor_property('AssetsToCook')
              if entry is not None and entry.get_path_name() not in replaced]
    paths = [entry.get_path_name() for entry in listed]
    for name in SYSTEMS.values():
        if object_path(f'{DEST}/{name}') not in paths:
            listed.append(unreal.load_asset(f'{DEST}/{name}'))
    cook.set_editor_property('AssetsToCook', listed)
    check(EAL.save_loaded_asset(cook, False), 'cook list saved')
    for entry in cook.get_editor_property('AssetsToCook'):
        log(f'cook {entry.get_path_name() if entry else entry}')
    log(f'RESULT DONE failures={len(failures)}')


try:
    main()
except Exception:
    import traceback
    log('FAIL ' + traceback.format_exc().replace('\n', ' | '))
finally:
    unreal.SystemLibrary.quit_editor()
