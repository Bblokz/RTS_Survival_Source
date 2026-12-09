"""Soviet Cold Mortar on a rail carriage (BTX_RusColdMortar): every Unreal asset, built headless.

The model is generated (Source/Tools/ColdMortar/model: build_model.py + blender_export.py write the three FBX and
model_info.json): the standing mortar, its wreck and a simple collision hull. Every material slot is named after an
existing project material (paths in model_info.json); nothing new is authored.

Run in a throwaway DebugGame editor on a DLL that has BTX_RusColdMortar (run_cold_mortar_build.sh):
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi -DisablePlugins=Fab
Steps from COLD_MORTAR_STEPS (comma list, default "meshes,bp"):
  meshes  import SM_RusColdMortar (+ _Wreck, _Col), materials by slot name, collision = the hull, Muzzle socket, LODs
  bp      Rus_Bxp_ColdMortar: a copy of Rus_Bxp_ContainerHut with the mortar mesh, helpers and the type
The building carries no firing logic: USkirmishColdMortarComponent on the skirmish controller fires it by its type and
reads the Muzzle socket (X along the barrel). The wreck is spawned by that component when the mortar dies.
Log: Saved/ColdMortar/build.log (also RTS_COLD_MORTAR_BUILD lines in the editor log). Rerun-safe.
"""
import json
import math
import os

import unreal

LOG_PATH = 'D:/UE5Projects/RTS_Survival/Saved/ColdMortar/build.log'
os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
_LOG = open(LOG_PATH, 'a', encoding='utf-8')


def log(msg):
    unreal.log('RTS_COLD_MORTAR_BUILD ' + msg)
    _LOG.write(msg + '\n')
    _LOG.flush()


EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary

MODEL = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'model').replace('\\', '/') + '/'
NAME = 'SM_RusColdMortar'
BXPS = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions'
HOME = BXPS + '/RusBuildings/ColdMortar'
MESHES = HOME + '/Meshes'
BP_NAME = 'Rus_Bxp_ColdMortar'
BP_PATH = HOME + '/' + BP_NAME
BASE_BP = BXPS + '/RusBuildings/Rus_Bxp_ContainerHut'
EXPANSION_TYPE = 'BTX_RusColdMortar'
EXPANSION_TYPE_PY = 'BTX_RUS_COLD_MORTAR'
MUZZLE_SOCKET = 'Muzzle'
LOD_SCREEN_SIZES = (1.0, 0.4, 0.18)
LOD_PERCENT = (1.0, 0.5, 0.25)
SELECTION_HEIGHT_HALF = 300.0
SELECTION_MARGIN = 60.0


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing ' + path)
    return asset


def save(asset):
    ok = EAL.save_loaded_asset(asset, False)
    if not ok:
        log('SAVE FAILED ' + asset.get_path_name())
    return ok


def uecp(action, category='blueprint', **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {'raw': raw}


def model_info():
    with open(MODEL + 'model_info.json', encoding='utf-8') as handle:
        return json.load(handle)


# ------------------------------------------------------------------------------------------------- meshes
def import_fbx(name):
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    data = ui.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.filename = MODEL + name + '.fbx'
    task.destination_path = MESHES
    task.destination_name = name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.options = ui
    TOOLS.import_asset_tasks([task])
    return load(MESHES + '/' + name)


def slot_names(mesh):
    return [str(m.get_editor_property('material_slot_name')) for m in mesh.get_editor_property('static_materials')]


def find_materials(names, info):
    """Slot name -> the project material of that name, from the paths model_info.json lists."""
    found = {}
    for name in names:
        path = info['slot_paths'].get(name)
        asset = unreal.load_asset(path) if path else None
        if isinstance(asset, unreal.MaterialInterface):
            found[name] = asset
        log('material %s -> %s' % (name, asset.get_path_name() if asset else 'MISSING'))
    return found


def finish_mesh(mesh, materials, collision=None):
    for index, slot in enumerate(slot_names(mesh)):
        material = materials.get(slot) or materials.get(slot.split('.')[0])
        if material is None:
            log('  UNMAPPED SLOT %s %d %s' % (mesh.get_name(), index, slot))
            continue
        mesh.set_material(index, material)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    if collision is not None:
        mesh.set_editor_property('complex_collision_mesh', collision)
        body = mesh.get_editor_property('body_setup')
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    save(mesh)


def add_lods(mesh):
    options = unreal.StaticMeshReductionOptions()
    options.set_editor_property('auto_compute_lod_screen_size', False)
    settings = []
    for size, pct in zip(LOD_SCREEN_SIZES, LOD_PERCENT):
        s = unreal.StaticMeshReductionSettings()
        s.set_editor_property('percent_triangles', pct)
        s.set_editor_property('screen_size', size)
        settings.append(s)
    options.set_editor_property('reduction_settings', settings)
    count = SMS.set_lods(mesh, options)
    log('LODs %s -> %d' % (mesh.get_name(), count))
    save(mesh)


def y_sign(mesh, info):
    """model_info.json is written in Unreal mesh space; +1 when the import agrees, -1 when it mirrored Y after all."""
    box = mesh.get_bounding_box()
    file_min = info['meshes'][NAME]['bounds_min_cm'][1]
    file_max = info['meshes'][NAME]['bounds_max_cm'][1]
    kept = abs(box.min.y - file_min) + abs(box.max.y - file_max)
    mirrored = abs(box.min.y + file_max) + abs(box.max.y + file_min)
    log('y bounds unreal %.1f..%.1f model %.1f..%.1f -> %s' % (box.min.y, box.max.y, file_min, file_max,
                                                               'kept' if kept <= mirrored else 'mirrored'))
    return 1.0 if kept <= mirrored else -1.0


def add_muzzle_socket(mesh, info):
    sign = y_sign(mesh, info)
    point = info['muzzle_cm']
    direction = info['fire_direction']
    location = unreal.Vector(point[0], point[1] * sign, point[2])
    aim = unreal.Vector(direction[0], direction[1] * sign, direction[2])
    yaw = math.degrees(math.atan2(aim.y, aim.x))
    pitch = math.degrees(math.atan2(aim.z, math.hypot(aim.x, aim.y)))
    old = mesh.find_socket(MUZZLE_SOCKET)
    if old is not None:
        mesh.remove_socket(old)
    socket = unreal.new_object(unreal.StaticMeshSocket, mesh)
    socket.set_editor_property('socket_name', MUZZLE_SOCKET)
    socket.set_editor_property('relative_location', location)
    socket.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
    mesh.add_socket(socket)
    log('socket %s at %s pitch=%.1f yaw=%.1f' % (MUZZLE_SOCKET, location, pitch, yaw))
    save(mesh)


def meshes():
    log('== meshes from ' + MODEL)
    info = model_info()
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        hull = import_fbx(NAME + '_Col')
        full = import_fbx(NAME)
        wreck = import_fbx(NAME + '_Wreck')
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    names = sorted(set(slot_names(full) + slot_names(wreck)))
    materials = find_materials(names, info)
    finish_mesh(hull, materials, hull)
    finish_mesh(full, materials, hull)
    # Nothing stands on or drives against the wreck: it is dressing until the next mortar goes up.
    finish_mesh(wreck, materials)
    add_muzzle_socket(full, info)
    add_lods(full)
    add_lods(wreck)
    for m in (full, wreck, hull):
        box = m.get_bounding_box()
        log('MESH %s tris=%d slots=%s bounds=%s..%s' % (m.get_name(), m.get_num_triangles(0), slot_names(m), box.min,
                                                     box.max))


# ------------------------------------------------------------------------------------------------- blueprint
def bp_component(bp, name_prefix):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None and obj.get_name().split('_GEN_VARIABLE')[0] == name_prefix:
            return obj, handle
    return None, None


def place_helpers(bp, box):
    centre = (box.min + box.max) * 0.5
    half = (box.max - box.min) * 0.5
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
    bar, _ = bp_component(bp, 'ProgressBarWidget')
    if bar:
        bar.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, box.max.z + 150.0))


def set_graph_pins(full):
    snap = uecp('get_blueprint_graph', blueprint_path=BP_PATH, graph_name='EventGraph', detail='full',
                include_unconnected_pins=True)
    nodes = snap.get('nodes', [])
    init = [n for n in nodes if any(p.get('name') == 'NewBuildingExpansionType' for p in n.get('pins', []))]
    log('init nodes %d (graph nodes %d)' % (len(init), len(nodes)))
    if len(init) != 1:
        log('graph keys ' + json.dumps(snap)[:800])
        raise RuntimeError('BP_InitBuildingExp node not found')
    for pin, value in (('NewBuildingMesh', full.get_path_name()), ('NewConstructionMesh', full.get_path_name()),
                       ('NewBuildingExpansionType', EXPANSION_TYPE)):
        r = uecp('set_pin_default', blueprint_path=BP_PATH, graph_name='EventGraph', node_id=init[0]['id'],
                 pin_name=pin, value=value)
        log('pin %s -> %s' % (pin, json.dumps(r)[:200]))


def bp():
    log('== bp')
    full = load(MESHES + '/' + NAME)
    hull = load(MESHES + '/' + NAME + '_Col')
    if not EAL.does_asset_exist(BP_PATH):
        EAL.duplicate_asset(BASE_BP, BP_PATH)
    blueprint = load(BP_PATH)
    building, _ = bp_component(blueprint, 'BuildingMeshComponent')
    building.set_editor_property('static_mesh', full)
    building.set_editor_property('relative_location', unreal.Vector(0, 0, 0))
    building.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    place_helpers(blueprint, hull.get_bounding_box())

    # The copied hut wires its own variable into BP_InitBuildingExp (and SetUnitSubtype): that, not the pin, is the type.
    cdo = unreal.get_default_object(blueprint.generated_class())
    mortar_type = getattr(unreal.BuildingExpansionType, EXPANSION_TYPE_PY)
    for prop in ('NewBuildingExpansionType', 'New Building Expansion Type'):
        try:
            log('variable %s before=%s' % (prop, cdo.get_editor_property(prop)))
            cdo.set_editor_property(prop, mortar_type)
            log('variable %s after=%s' % (prop, cdo.get_editor_property(prop)))
            break
        except Exception as error:  # noqa: BLE001 - try the display spelling next
            log('variable %s: %r' % (prop, error))
    health, _ = bp_component(blueprint, 'Health')
    if health:
        # No damaged mesh: a health level swap would put the hut's damage states onto the mortar.
        health.set_editor_property('HealthLevelsToNotifyOn', [])
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    save(blueprint)
    set_graph_pins(full)
    r = uecp('compile_blueprint', blueprint_path=BP_PATH)
    log('compile ' + json.dumps(r)[:400])
    log('BP saved=%s' % EAL.save_asset(BP_PATH, False))
    blueprint = load(BP_PATH)
    cdo = unreal.get_default_object(blueprint.generated_class())
    for handle in SDS.k2_gather_subobject_data_for_blueprint(blueprint):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), blueprint)
        if obj is not None:
            log('  comp %s %s' % (obj.get_name(), obj.get_class().get_name()))


STEPS = [s.strip() for s in os.environ.get('COLD_MORTAR_STEPS', 'meshes,bp').split(',') if s.strip()]
log('==== run steps=%s' % STEPS)
try:
    for step in STEPS:
        {'meshes': meshes, 'bp': bp}[step]()
    log('==== DONE')
except Exception as error:  # noqa: BLE001 - logged for the runner
    log('==== FAILED %r' % error)
    raise
