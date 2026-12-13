"""Short Soviet wall Blueprints: set the BP_InitBuildingExp mesh pins to the Blueprint's own mesh.

The copies made by ue_build_short_walls_bp.py carry the straight's init graph, whose NewConstructionMesh pin names
SM_RustedRefinery_WalkableWall: a half or quarter under construction would show a full straight. Same fix as
ue_wall_construction_mesh.py, limited to the four short wall Blueprints, and the pins are read back after the fix.
Needs the in-process UECP script bridge (unreal.UECPScriptBridge, from BpGeneratorUltimate): run headless WITHOUT
disabling BpGeneratorUltimate (-DisablePlugins=Fab only), as the inner corner's pin fix was run.
Adds the pin part to Saved/SkirmishAI/Walls/short_walls.json.
"""
import json
import os

import unreal

WALL = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/'
BPS = ['Rus_Building_WallHalf', 'Rus_Building_WallHalf_Soviet', 'Rus_Building_WallQuarter', 'Rus_Building_WallQuarter_Soviet']
PINS = ('NewBuildingMesh', 'NewConstructionMesh')
SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
OUT_JSON = os.path.join(SAVED, 'SkirmishAI', 'Walls', 'short_walls.json')
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary


def log(*args):
    unreal.log('RTS_SHORT_WALLS_PINS ' + ' '.join(str(a) for a in args))


def uecp(action, category='blueprint', **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {'raw': raw}


def component_mesh(bp):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None and obj.get_name().split('_GEN_VARIABLE')[0] == 'BuildingMeshComponent':
            mesh = obj.get_editor_property('static_mesh')
            return mesh.get_path_name() if mesh else ''
    return ''


def read_pins(path):
    snap = uecp('get_blueprint_graph', blueprint_path=path, graph_name='EventGraph', detail='full', include_unconnected_pins=True)
    nodes = [n for n in snap.get('nodes', []) if any(p.get('name') == 'NewBuildingExpansionType' for p in n.get('pins', []))]
    out = []
    for node in nodes:
        pins = {}
        for pin in node.get('pins', []):
            if pin.get('name') in PINS:
                pins[pin['name']] = {'default': pin.get('default_object') or pin.get('default_value') or pin.get('default'),
                                     'linked': bool(pin.get('links') or pin.get('linked_to'))}
        out.append({'id': node.get('id'), 'pins': pins})
    return out


def fix(name):
    path = WALL + name
    bp = unreal.load_asset(path)
    own = component_mesh(bp)
    before = read_pins(path)
    changed = []
    for node in before:
        for pin_name, pin in node['pins'].items():
            wrong = (not pin['linked']) and own and pin['default'] and str(pin['default']).split('.')[0] != own.split('.')[0]
            if wrong:
                result = uecp('set_pin_default', blueprint_path=path, graph_name='EventGraph', node_id=node['id'],
                              pin_name=pin_name, value=own)
                changed.append([pin_name, pin['default'], own, json.dumps(result)[:200]])
    entry = {'component_mesh': own, 'before': before, 'changed': changed}
    if changed:
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        entry['saved'] = unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False)
    entry['after'] = read_pins(path)
    log(name, json.dumps(entry)[:800])
    return entry


def main():
    report = {}
    if os.path.exists(OUT_JSON):
        with open(OUT_JSON) as handle:
            report = json.load(handle)
    if not hasattr(unreal, 'UECPScriptBridge'):
        report['init_pins'] = {'error': 'unreal.UECPScriptBridge missing (BpGeneratorUltimate not loaded): pins NOT fixed'}
        log(report['init_pins']['error'])
    else:
        report['init_pins'] = {name: fix(name) for name in BPS}
    with open(OUT_JSON, 'w') as handle:
        json.dump(report, handle, indent=1)
    log('done')


main()
