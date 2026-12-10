"""Soviet air drop field (BTX_RusAirDropField): the Blueprint and the data asset, built headless.

The field is the air control tower (Rus_Building_AirControlTower, concept E "Shukhov") with the intro landing pad
(SM_LandingPad_Soviet, 21 m PSP square) beside it on +X. No new meshes or materials.
Run in a throwaway DebugGame editor on a DLL that has BTX_RusAirDropField + UAirDropFieldComponent
(run_air_drop_field_build.sh):
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi -DisablePlugins=Fab
Steps from AIR_DROP_FIELD_STEPS (comma list, default "da,bp"):
  da   DA_SkirmishAirDropField in /Game/RTS_Survival/Blueprints/Player/EnemySkirmish (C++ defaults = starting values;
       an existing asset is left as it is, so hand tuning survives a rerun)
  bp   Rus_Bxp_AirDropField: a copy of the tower Blueprint + LandingPad mesh + AirDropField component + the type
Layout (actor space, cm): tower x -840..880, y -700..715 (radio hut on -Y); pad centre (PAD_X, 0), 2100 square, so
the field covers x -840..3150. Keep PAD_X in step with the skirmish recipe (SkirmishConstructionComponent.cpp:
FootprintOffsetX 1155, HalfExtent 2050 x 1150) and UAirDropFieldComponent::LandingPointOffset.
Log: Saved/AirDropField/build.log (RTS_AIR_DROP_FIELD_BUILD lines in the editor log). Rerun-safe.
"""
import json
import os

import unreal

LOG_PATH = 'D:/UE5Projects/RTS_Survival/Saved/AirDropField/build.log'
os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
_LOG = open(LOG_PATH, 'a', encoding='utf-8')


def log(msg):
    unreal.log('RTS_AIR_DROP_FIELD_BUILD ' + msg)
    _LOG.write(msg + '\n')
    _LOG.flush()


EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary

BXPS = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions'
TOWER_BP = BXPS + '/RusBuildings/AirControlTower/Rus_Building_AirControlTower'
HOME = BXPS + '/RusBuildings/AirDropField'
BP_NAME = 'Rus_Bxp_AirDropField'
BP_PATH = HOME + '/' + BP_NAME
PAD_MESH = '/Game/RTS_Survival/Blueprints/Environment/IntroMission/LandingField/SM_LandingPad_Soviet'
DA_FOLDER = '/Game/RTS_Survival/Blueprints/Player/EnemySkirmish'
DA_NAME = 'DA_SkirmishAirDropField'
EXPANSION_TYPE = 'BTX_RusAirDropField'
EXPANSION_TYPE_PY = 'BTX_RUS_AIR_DROP_FIELD'
PAD_COMPONENT = 'LandingPad'
FIELD_COMPONENT = 'AirDropField'
PAD_X = 2100.0
# The pad is 19.2 cm tall (bottom face at z 0). Runtime nav ignores it, so paratroopers and rope-slung vehicles are set
# down at ground height: a colliding pad would trap them inside it (path following "blocked"). Sunk so ~7 cm shows,
# with no collision, units stand on the ground through it.
PAD_Z = -12.0
FIELD_MIN = unreal.Vector(-840.0, -1050.0, 0.0)
FIELD_MAX = unreal.Vector(PAD_X + 1050.0, 1050.0, 2180.0)
SELECTION_HEIGHT_HALF = 400.0
SELECTION_MARGIN = 60.0


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing ' + path)
    return asset


def uecp(action, category='blueprint', **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {'raw': raw}


# ------------------------------------------------------------------------------------------------- data asset
def da():
    log('== da')
    path = DA_FOLDER + '/' + DA_NAME
    if EAL.does_asset_exist(path):
        log('DA exists, kept: ' + path)
        return
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', unreal.SkirmishAirDropFieldSettings)
    asset = TOOLS.create_asset(DA_NAME, DA_FOLDER, unreal.SkirmishAirDropFieldSettings, factory)
    if asset is None:
        raise RuntimeError('could not create ' + path)
    log('DA saved=%s' % EAL.save_loaded_asset(asset, False))
    for difficulty in ('new_to_rts', 'normal', 'hard', 'brutal', 'ironman'):
        settings = asset.get_editor_property(difficulty)
        packages = settings.get_editor_property('packages')
        log('  %s first=%.0f interval=%.0f packages=%d' % (difficulty, settings.get_editor_property(
            'first_drop_delay_seconds'), settings.get_editor_property('drop_interval_seconds'), len(packages)))


# ------------------------------------------------------------------------------------------------- blueprint
def gather(bp):
    out = []
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        out.append((obj, handle))
    return out


def bp_component(bp, name_prefix):
    for obj, handle in gather(bp):
        if obj is not None and obj.get_name().split('_GEN_VARIABLE')[0] == name_prefix:
            return obj, handle
    return None, None


def add_component(bp, parent_handle, component_class, name):
    existing, handle = bp_component(bp, name)
    if existing is not None:
        return existing, handle
    params = unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=component_class,
                                          blueprint_context=bp)
    handle, fail = SDS.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError('add %s failed: %s' % (name, fail))
    SDS.rename_subobject(handle, unreal.Text(name))
    obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
    log('added %s (%s)' % (obj.get_name(), component_class.static_class().get_name()))
    return obj, handle


def place_helpers(bp):
    centre = (FIELD_MIN + FIELD_MAX) * 0.5
    half = (FIELD_MAX - FIELD_MIN) * 0.5
    selection, _ = bp_component(bp, 'bpSelectionArea')
    if selection:
        selection.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, SELECTION_HEIGHT_HALF))
        selection.set_editor_property('relative_scale3d', unreal.Vector(1, 1, 1))
        selection.set_editor_property('box_extent', unreal.Vector(half.x, half.y, SELECTION_HEIGHT_HALF))
    decal, _ = bp_component(bp, 'SelectedDecal')
    if decal:
        decal.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, 0))
        # The decal projects down its X: its Y and Z spread over the ground.
        decal.set_editor_property('relative_scale3d', unreal.Vector(30.0, half.y + SELECTION_MARGIN,
                                                                    half.x + SELECTION_MARGIN))
    log('helpers selection=%s decal=%s' % (selection is not None, decal is not None))


def set_type_pin():
    snap = uecp('get_blueprint_graph', blueprint_path=BP_PATH, graph_name='EventGraph', detail='full',
                include_unconnected_pins=True)
    nodes = snap.get('nodes', [])
    init = [n for n in nodes if any(p.get('name') == 'NewBuildingExpansionType' for p in n.get('pins', []))]
    log('init nodes %d (graph nodes %d)' % (len(init), len(nodes)))
    for node in init:
        pin = next(p for p in node.get('pins', []) if p.get('name') == 'NewBuildingExpansionType')
        if pin.get('connected_to'):
            log('  type pin is wired (%s): the CDO variable sets the type' % pin.get('connected_to'))
            continue
        r = uecp('set_pin_default', blueprint_path=BP_PATH, graph_name='EventGraph', node_id=node['id'],
                 pin_name='NewBuildingExpansionType', value=EXPANSION_TYPE)
        log('  pin -> %s' % json.dumps(r)[:200])


def bp():
    log('== bp')
    if not EAL.does_asset_exist(BP_PATH):
        if not EAL.duplicate_asset(TOWER_BP, BP_PATH):
            raise RuntimeError('duplicate failed')
        log('duplicated ' + TOWER_BP)
    blueprint = load(BP_PATH)
    handles = gather(blueprint)
    root_handle = handles[0][1]
    building, building_handle = bp_component(blueprint, 'BuildingMeshComponent')
    if building is None:
        raise RuntimeError('no BuildingMeshComponent')

    pad, _ = add_component(blueprint, building_handle, unreal.StaticMeshComponent, PAD_COMPONENT)
    pad.set_editor_property('static_mesh', load(PAD_MESH))
    pad.set_editor_property('relative_location', unreal.Vector(PAD_X, 0.0, PAD_Z))
    pad.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    # Decoration only (see PAD_Z): no collision, no nav influence.
    pad.set_editor_property('can_ever_affect_navigation', False)
    pad.set_collision_profile_name('NoCollision')
    pad.set_editor_property('generate_overlap_events', False)

    field, _ = add_component(blueprint, root_handle, unreal.AirDropFieldComponent, FIELD_COMPONENT)
    field.set_editor_property('PadComponentName', PAD_COMPONENT)
    field.set_editor_property('LandingPointOffset', unreal.Vector(PAD_X, 0.0, 0.0))

    place_helpers(blueprint)

    # The copied tower wires its own variable into BP_InitBuildingExp: that variable, not the pin, is the type.
    cdo = unreal.get_default_object(blueprint.generated_class())
    field_type = getattr(unreal.BuildingExpansionType, EXPANSION_TYPE_PY)
    for prop in ('NewBuildingExpansionType', 'New Building Expansion Type'):
        try:
            log('variable %s before=%s' % (prop, cdo.get_editor_property(prop)))
            cdo.set_editor_property(prop, field_type)
            log('variable %s after=%s' % (prop, cdo.get_editor_property(prop)))
            break
        except Exception as error:  # noqa: BLE001 - try the display spelling next
            log('variable %s: %r' % (prop, error))
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    EAL.save_loaded_asset(blueprint, False)
    set_type_pin()
    r = uecp('compile_blueprint', blueprint_path=BP_PATH)
    log('compile ' + json.dumps(r)[:400])
    log('BP saved=%s' % EAL.save_asset(BP_PATH, False))

    blueprint = load(BP_PATH)
    cdo = unreal.get_default_object(blueprint.generated_class())
    for prop in ('NewBuildingExpansionType', 'New Building Expansion Type'):
        try:
            log('check variable %s=%s' % (prop, cdo.get_editor_property(prop)))
            break
        except Exception:  # noqa: BLE001
            pass
    for obj, _ in gather(blueprint):
        if obj is not None:
            extra = ''
            if obj.get_name().startswith(PAD_COMPONENT):
                extra = ' mesh=%s loc=%s collision=%s' % (obj.get_editor_property('static_mesh').get_name(),
                                                          obj.get_editor_property('relative_location'),
                                                          obj.get_collision_profile_name())
            log('  comp %s %s%s' % (obj.get_name(), obj.get_class().get_name(), extra))


STEPS = [s.strip() for s in os.environ.get('AIR_DROP_FIELD_STEPS', 'da,bp').split(',') if s.strip()]
log('==== run steps=%s' % STEPS)
try:
    for step in STEPS:
        {'da': da, 'bp': bp}[step]()
    log('==== DONE')
except Exception as error:  # noqa: BLE001 - logged for the runner
    log('==== FAILED %r' % error)
    raise
