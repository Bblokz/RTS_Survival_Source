"""Headless: lays the rounds of the B-4 and ML-20 pits with the tip to the gun and tags the rack's top round.

UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this file> [env TURN_ROUNDS_REPORT=<json>]

The shell meshes (SM_B4_Cartridge, SM_ML20Pit_Shell) have their tip at +Y and their pivot off the middle. The build scripts
(build_ml20_pit.py, build_b4_concrete_runner.py) place them with yaw 90, tip to the rear; this turns every round half a
circle about the middle of its mesh, so it stays exactly where the crew's hands are. Run it after either build script. A
Blueprint whose rounds already point to the gun is left alone, only its tags are checked.

Tags for UGunPitCrewComponent (FGunPitRackRoundSettings): RackShell3 = PitRackRound, RunnerShell = PitRefillRound.
"""
import json
import os
import traceback

import unreal

ROOT = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/'
TURRETS = ['B4_203MM/Pit/RTS_BP_EmbTurret_B4Pit', 'B4_203MM/Pit/RTS_BP_EmbTurret_B4Pit_Concrete',
           'ML20_152MM/Pit/RTS_BP_EmbTurret_ML20Pit', 'ML20_152MM/Pit/RTS_BP_EmbTurret_ML20Pit_Concrete']
ALWAYS = ['Shell', 'RackShell1', 'RackShell2', 'RackShell3']
CONCRETE = ['ReadyShell1', 'ReadyShell2', 'RunnerShell']
TAGS = {'RackShell3': 'PitRackRound', 'RunnerShell': 'PitRefillRound'}
report = {'turrets': {}, 'errors': []}


def static_meshes(blueprint):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    found = {}
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        component = library.get_object_for_blueprint(library.get_data(handle), blueprint)
        if isinstance(component, unreal.StaticMeshComponent):
            found[component.get_name().split('_GEN')[0]] = component
    return found


def middle(component):
    box = component.static_mesh.get_bounding_box()
    return (box.min + box.max) * 0.5


def placed(component):
    return unreal.Transform(component.get_editor_property('relative_location'),
                            component.get_editor_property('relative_rotation'), unreal.Vector(1.0, 1.0, 1.0))


def turn(component):
    """Half a turn about the mesh's own up axis through its middle; returns how far the middle moved (0)."""
    centre, before = middle(component), placed(component)
    half_turn = unreal.Transform(unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=180), unreal.Vector(1, 1, 1))
    rotation = half_turn.multiply(before).rotation.rotator()
    old_middle = before.transform_location(centre)
    turned = unreal.Transform(unreal.Vector(0, 0, 0), rotation, unreal.Vector(1, 1, 1))
    location = old_middle - turned.transform_location(centre)
    component.set_editor_property('relative_rotation', rotation)
    component.set_editor_property('relative_location', location)
    return (placed(component).transform_location(centre) - old_middle).length()


def tip(component):
    return placed(component).transform_direction(unreal.Vector(0.0, 1.0, 0.0))


def row(component):
    p, r, t = component.get_editor_property('relative_location'), component.get_editor_property('relative_rotation'), tip(component)
    return {'location': [round(v, 3) for v in (p.x, p.y, p.z)], 'yaw': round(r.yaw, 3),
            'pitch_roll': [round(r.pitch, 3), round(r.roll, 3)], 'tip': [round(v, 3) for v in (t.x, t.y, t.z)],
            'tags': [str(tag) for tag in component.get_editor_property('component_tags')]}


def fix(path):
    blueprint = unreal.load_asset(ROOT + path)
    parts = static_meshes(blueprint)
    names = ALWAYS + [n for n in CONCRETE if n in parts]
    missing = [n for n in ALWAYS if n not in parts] + ([n for n in CONCRETE if n not in parts] if path.endswith('_Concrete') else [])
    if missing:
        raise RuntimeError(f'{path}: no component {missing}')
    result = {'before': {n: row(parts[n]) for n in names}}
    # The rack's top round decides: the others were all placed from it, so they turn together or not at all.
    backwards = tip(parts['RackShell3']).x < 0.0
    changed = backwards
    if backwards:
        result['middle_moved'] = {n: round(turn(parts[n]), 4) for n in names}
        if max(result['middle_moved'].values()) > 0.01:
            raise RuntimeError(f'{path}: a round moved off its place {result["middle_moved"]}')
    for name, tag in TAGS.items():
        if name not in parts:
            continue
        tags = list(parts[name].get_editor_property('component_tags'))
        if tag not in [str(t) for t in tags]:
            parts[name].set_editor_property('component_tags', tags + [unreal.Name(tag)])
            changed = True
    result['after'] = {n: row(parts[n]) for n in names}
    if changed:
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        result['saved'] = unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False)
        # Read again: compiling must not have thrown the values away.
        parts = static_meshes(blueprint)
        kept = {n: row(parts[n]) for n in names} == result['after']
        if not (result['saved'] and kept):
            raise RuntimeError(f'{path}: saved={result["saved"]} kept={kept}')
    result['turned'] = backwards
    report['turrets'][path] = result
    unreal.log(f'TURN_ROUNDS {path.split("/")[-1]} turned={backwards} saved={result.get("saved", "unchanged")}')


for turret in TURRETS:
    try:
        fix(turret)
    except Exception:
        report['errors'].append(traceback.format_exc())
        unreal.log_error('TURN_ROUNDS ' + traceback.format_exc())
if os.environ.get('TURN_ROUNDS_REPORT'):
    with open(os.environ['TURN_ROUNDS_REPORT'], 'w') as handle:
        json.dump(report, handle, indent=1)
unreal.log(f'TURN_ROUNDS done errors={len(report["errors"])}')
