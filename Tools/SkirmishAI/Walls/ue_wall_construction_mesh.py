"""Soviet wall pieces: report (and with FIX = True, repair) the BP_InitBuildingExp mesh pins.

The skirmish wall check (check_wall_ring.py) saw straights under construction showing SM_RustedRefinery_WalkableGate:
the copied wall Blueprints pass the gate mesh as NewConstructionMesh. A pin that names another piece's mesh is set to
the Blueprint's own BuildingMeshComponent mesh. Run headless with the UECP script bridge (BpGeneratorUltimate on).
"""
import json

import unreal

FIX = True
WALL = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/'
BPS = ['Rus_Building_Wall', 'Rus_Building_Wall_Soviet', 'Rus_Building_WallFlag', 'Rus_Building_WallFlag_Soviet',
       'Rus_Building_WallLeftConnection', 'Rus_Building_WallLeftConnection_Soviet', 'Rus_Building_GateWired',
       'Rus_Building_GateWired_Soviet', 'Rus_Building_WallInnerCorner', 'Rus_Building_WallInnerCorner_Soviet']
PINS = ('NewBuildingMesh', 'NewConstructionMesh')
OUT = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/RusHQ/wall_pins.json'
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary


def log(*args):
    print('[WallPins]', *args)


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


def main():
    report = {}
    for name in BPS:
        path = WALL + name
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            report[name] = 'missing'
            continue
        bp = unreal.load_asset(path)
        own = component_mesh(bp)
        snap = uecp('get_blueprint_graph', blueprint_path=path, graph_name='EventGraph', detail='full',
                    include_unconnected_pins=True)
        nodes = [n for n in snap.get('nodes', []) if any(p.get('name') == 'NewBuildingExpansionType' for p in n.get('pins', []))]
        entry = {'component_mesh': own, 'init_nodes': []}
        changed = False
        for node in nodes:
            pins = {}
            for pin in node.get('pins', []):
                if pin.get('name') in PINS:
                    pins[pin['name']] = {'default': pin.get('default_object') or pin.get('default_value') or pin.get('default'),
                                         'linked': bool(pin.get('links') or pin.get('linked_to'))}
            entry['init_nodes'].append({'id': node.get('id'), 'pins': pins})
            for pin_name, pin in pins.items():
                wrong = (not pin['linked']) and own and pin['default'] and str(pin['default']).split('.')[0] != own.split('.')[0]
                if FIX and wrong:
                    result = uecp('set_pin_default', blueprint_path=path, graph_name='EventGraph', node_id=node['id'],
                                  pin_name=pin_name, value=own)
                    log(name, pin_name, pin['default'], '->', own, json.dumps(result)[:160])
                    changed = True
        if changed:
            unreal.BlueprintEditorLibrary.compile_blueprint(bp)
            entry['saved'] = unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False)
        report[name] = entry
        log(name, json.dumps(entry)[:400])
    with open(OUT, 'w') as handle:
        json.dump(report, handle, indent=1)
    log('done')


main()
