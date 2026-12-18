# Builds Rus_BXP_FuelDepot, the skirmish AI's fuel depot (BTX_RusFuelDepot): a copy of Rus_BXP_LongCamoBunker (its
# own graph sets the expansion type, so a child could not change it) with the UFuelDeliveryDepotComponent and the three
# UFuelDeliveryNodeComponents of Rus_BXP_LongCamoBunker_FuelDepot (same local layout: crane west of the bunker, truck
# parked parallel on its east side heading +Y). The skirmish AI starts it once built and moves the truck home to the
# map edge (SkirmishFuelDepot.cpp). Keep the footprint in SkirmishConstructionComponent.cpp in step with NODES.
# Needs a DebugGame DLL with BTX_RusFuelDepot. Headless, rerun-safe:
#   UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi
# Logs 'RTS_PY ' lines.
import json

import unreal

FOLDER = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers'
SOURCE_BP = FOLDER + '/Rus_BXP_LongCamoBunker'
INTRO_DEPOT_BP = FOLDER + '/Rus_BXP_LongCamoBunker_FuelDepot'
BP_PATH = FOLDER + '/Rus_BXP_FuelDepot'
EXPANSION_TYPE = 'BTX_RusFuelDepot'
# name, role, colour, local location, local yaw (copied from Rus_BXP_LongCamoBunker_FuelDepot)
NODES = [
    ('FuelTruckSpawnNode', unreal.FuelDeliveryNodeRole.TRUCK_SPAWN, unreal.LinearColor(1.0, 0.35, 0.0, 1.0),
     unreal.Vector(503.0, -3448.0, 318.0), 90.0),
    ('FuelTruckParkNode', unreal.FuelDeliveryNodeRole.TRUCK_PARK, unreal.LinearColor(0.1, 1.0, 0.2, 1.0),
     unreal.Vector(503.0, 35.0, -1.0), 90.0),
    ('FuelCraneNode', unreal.FuelDeliveryNodeRole.CRANE, unreal.LinearColor(0.0, 0.85, 1.0, 1.0),
     unreal.Vector(-487.0, -98.0, 0.0), 0.0),
]
EAL = unreal.EditorAssetLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary


def log(text):
    unreal.log_warning('RTS_PY ' + text)


def uecp(action, category='blueprint', **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {'raw': raw}


def gather(bp):
    out = {}
    root = None
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        data = SDS.k2_find_subobject_data_from_handle(handle)
        obj = SLIB.get_object_for_blueprint(data, bp)
        if obj is None:
            continue
        out[obj.get_name().split('_GEN_VARIABLE')[0]] = (handle, obj)
        if root is None and SLIB.is_root_component(data):
            root = handle
    return out, root


def ensure_component(bp, name, component_class, attach_to_root):
    components, root = gather(bp)
    if name in components:
        return components[name][1]
    parent = root if attach_to_root else SDS.k2_gather_subobject_data_for_blueprint(bp)[0]
    params = unreal.AddNewSubobjectParams(parent_handle=parent, new_class=component_class, blueprint_context=bp)
    handle, fail = SDS.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError('add %s failed: %s' % (name, fail))
    SDS.rename_subobject(handle, unreal.Text(name))
    components, _ = gather(bp)
    if name not in components:
        raise RuntimeError('added %s but cannot find it' % name)
    log('added ' + name)
    return components[name][1]


def set_type_pins():
    found = 0
    for graph in ('EventGraph', 'Construction Script', 'UserConstructionScript'):
        snap = uecp('get_blueprint_graph', blueprint_path=BP_PATH, graph_name=graph, detail='full',
                    include_unconnected_pins=True)
        nodes = snap.get('nodes', []) if isinstance(snap, dict) else []
        for node in nodes:
            pin = next((p for p in node.get('pins', []) if p.get('name') == 'NewBuildingExpansionType'), None)
            if pin is None:
                continue
            found += 1
            log('graph %s node %s type pin default=%s connected=%s' % (graph, node.get('id'), pin.get('default_value'),
                                                                     pin.get('connected_to')))
            if pin.get('connected_to'):
                continue
            result = uecp('set_pin_default', blueprint_path=BP_PATH, graph_name=graph, node_id=node['id'],
                          pin_name='NewBuildingExpansionType', value=EXPANSION_TYPE)
            log('  set -> %s' % json.dumps(result)[:200])
    log('init nodes with a type pin: %d' % found)
    return found


def copy_depot_classes(depot):
    intro = unreal.load_asset(INTRO_DEPOT_BP)
    components, _ = gather(intro)
    source = components.get('FuelDeliveryDepot')
    if source is None:
        raise RuntimeError('intro depot has no FuelDeliveryDepot component')
    for prop in ('truck_class', 'crane_class', 'training_points_per_delivery', 'refill_seconds',
                 'first_truck_delay_seconds', 'approach_distance'):
        value = source[1].get_editor_property(prop)
        depot.set_editor_property(prop, value)
        log('depot %s=%s' % (prop, value))


def main():
    if not EAL.does_asset_exist(BP_PATH):
        if not EAL.duplicate_asset(SOURCE_BP, BP_PATH):
            raise RuntimeError('duplicate failed')
        log('duplicated ' + SOURCE_BP)
    bp = unreal.load_asset(BP_PATH)
    depot = ensure_component(bp, 'FuelDeliveryDepot', unreal.FuelDeliveryDepotComponent, False)
    copy_depot_classes(depot)
    for name, role, colour, location, yaw in NODES:
        node = ensure_component(bp, name, unreal.FuelDeliveryNodeComponent, True)
        node.set_editor_property('node_role', role)
        node.set_editor_property('node_color', colour)
        node.set_editor_property('relative_location', location)
        node.set_editor_property('relative_rotation', unreal.Rotator(0.0, 0.0, yaw))
        log('node %s local=%s yaw=%.0f' % (name, location, yaw))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    if set_type_pins() == 0:
        raise RuntimeError('no InitBuildingExpansion type pin in ' + BP_PATH)
    result = uecp('compile_blueprint', blueprint_path=BP_PATH)
    log('compile ' + json.dumps(result)[:300])
    log('saved=%s' % EAL.save_asset(BP_PATH, False))
    components, _ = gather(unreal.load_asset(BP_PATH))
    log('components ' + ', '.join(sorted(components)))


try:
    main()
    log('DONE')
except Exception as error:  # noqa: BLE001 - logged for the runner
    log('FAILED %r' % error)
