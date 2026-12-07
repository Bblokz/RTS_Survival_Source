"""Soviet construction crane (BTX_RusConstructionCrane): every Unreal asset, built headless.

The look is the existing Soviet grab crane (SovietCrane_1: SM_SovietCrane_Rigged_Animated + Anim_SovietCrane_1..6)
on its camo concrete pedestal, at CRANE_SCALE of its modelled size (the map dressing BP_Dest_SovietCrane_1 uses 0.5).
Static meshes come from Blender (blend_export_static.py): the whole crane at rest (construction mesh) and the pedestal
alone (built mesh under the animated skeletal crane).

Run in a throwaway Development editor on a DLL that has BTX_RusConstructionCrane and UBxpAnimatedCraneComponent
(run_construction_crane_build.sh):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi -DisablePlugins=Fab
Steps from CONSTRUCTION_CRANE_STEPS (comma list, default "meshes,bp"):
  meshes  import SM_RusConstructionCrane (+ _Base), materials from the skeletal crane, collision = the pedestal
  bp      Rus_Bxp_ConstructionCrane: a copy of Rus_Bxp_ContainerHut with the crane meshes, the skeletal crane
          (tag AnimatedCrane), the AnimatedCrane component (cycles + built mesh), helpers and the BP_InitBuildingExp pins
Log: Saved/SovietCrane/build.log (also RTS_CONSTRUCTION_CRANE_BUILD lines in the editor log). Rerun-safe.
"""
import json
import os

import unreal

LOG_PATH = 'D:/UE5Projects/RTS_Survival/Saved/SovietCrane/build.log'
os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
_LOG = open(LOG_PATH, 'a', encoding='utf-8')


def log(msg):
    unreal.log('RTS_CONSTRUCTION_CRANE_BUILD ' + msg)
    _LOG.write(msg + '\n')
    _LOG.flush()


EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/SovietsStuff/SovietCrane/ConstructionCraneBxp/'
NAME = 'SM_RusConstructionCrane'
BXPS = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions'
HOME = BXPS + '/RusBuildings/ConstructionCrane'
MESHES = HOME + '/Meshes'
BP_NAME = 'Rus_Bxp_ConstructionCrane'
BP_PATH = HOME + '/' + BP_NAME
BASE_BP = BXPS + '/RusBuildings/Rus_Bxp_ContainerHut'
EXPANSION_TYPE = 'BTX_RusConstructionCrane'
CRANES = BXPS + '/RusBuildings/Cranes/SovietCrane_1'
SK_CRANE = CRANES + '/SM_SovietCrane_Rigged_Animated'
CYCLES = [CRANES + '/Anims/Anim_SovietCrane_%d' % i for i in range(1, 7)]

# The skeletal crane is modelled in metres-as-centimetres (15.2 units wide); 60 gives a 9 m pedestal and a ~9 m mast.
CRANE_SCALE = 0.6
SK_COMPONENT_SCALE = 100.0 * CRANE_SCALE
SELECTION_HALF = unreal.Vector(470.0, 450.0, 300.0)
LOD_SCREEN_SIZES = (1.0, 0.45, 0.22)
LOD_PERCENT = (1.0, 0.5, 0.25)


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
    data.set_editor_property('import_uniform_scale', CRANE_SCALE)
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


def skeletal_materials():
    """Slot name -> material of the skeletal crane, so the static copies look exactly like it."""
    sk = load(SK_CRANE)
    out = {}
    for m in sk.get_editor_property('materials'):
        out[str(m.get_editor_property('material_slot_name'))] = m.get_editor_property('material_interface')
    log('skeletal crane slots %s' % {k: (v.get_name() if v else None) for k, v in out.items()})
    return out


def finish_mesh(mesh, materials, collision=None):
    names = list(materials.keys())
    for index, slot in enumerate(slot_names(mesh)):
        material = materials.get(slot)
        if material is None:
            # Blender slot names can differ in suffix from the skeletal import (e.g. ".001"): match the stem.
            stem = slot.split('.')[0].lower()
            match = [n for n in names if n.lower().startswith(stem) or stem.startswith(n.lower())]
            material = materials[match[0]] if match else None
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


def meshes():
    log('== meshes')
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        base = import_fbx(NAME + '_Base')
        full = import_fbx(NAME)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    materials = skeletal_materials()
    # The pedestal is what blocks: both meshes collide as the pedestal (the boom stands over the ground, not on it).
    finish_mesh(base, materials, base)
    finish_mesh(full, materials, base)
    add_lods(full)
    for m in (full, base):
        box = m.get_bounding_box()
        log('MESH %s tris=%d slots=%s bounds=%s..%s' % (m.get_name(), m.get_num_triangles(0), slot_names(m), box.min,
                                                     box.max))
    sk_box = load(SK_CRANE).get_bounds()
    log('SK bounds origin=%s extent=%s (x%.0f in the BP)' % (sk_box.origin, sk_box.box_extent, SK_COMPONENT_SCALE))


# ------------------------------------------------------------------------------------------------- blueprint
def bp_component(bp, name_prefix):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None and obj.get_name().split('_GEN_VARIABLE')[0] == name_prefix:
            return obj, handle
    return None, None


def add_component(bp, parent_handle, cls, name):
    obj, handle = bp_component(bp, name)
    if obj is not None:
        return obj
    params = unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=cls, blueprint_context=bp)
    handle, fail = SDS.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError('adding %s failed: %s' % (name, fail))
    SDS.rename_subobject(handle, unreal.Text(name))
    return SLIB.get_object(SLIB.get_data(handle))


def place_helpers(bp, centre):
    selection, _ = bp_component(bp, 'bpSelectionArea')
    if selection:
        selection.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, SELECTION_HALF.z))
        selection.set_editor_property('relative_scale3d', unreal.Vector(1, 1, 1))
        selection.set_editor_property('box_extent', SELECTION_HALF)
    decal, _ = bp_component(bp, 'SelectedDecal')
    if decal:
        decal.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, 0))
        # The hut's decal is 1000 x 820 cm (scale 500 x 410 on a unit decal): widen it to the pedestal.
        decal.set_editor_property('relative_scale3d', unreal.Vector(30.0, SELECTION_HALF.y + 60, SELECTION_HALF.x + 60))
    bar, _ = bp_component(bp, 'ProgressBarWidget')
    if bar:
        bar.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, 1000.0))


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
    base = load(MESHES + '/' + NAME + '_Base')
    if not EAL.does_asset_exist(BP_PATH):
        EAL.duplicate_asset(BASE_BP, BP_PATH)
    blueprint = load(BP_PATH)
    building, building_handle = bp_component(blueprint, 'BuildingMeshComponent')
    building.set_editor_property('static_mesh', full)
    building.set_editor_property('relative_location', unreal.Vector(0, 0, 0))
    building.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    box = base.get_bounding_box()
    centre = (box.min + box.max) * 0.5
    place_helpers(blueprint, centre)

    crane = add_component(blueprint, building_handle, unreal.SkeletalMeshComponent, 'Crane')
    crane.set_editor_property('skeletal_mesh_asset', load(SK_CRANE))
    crane.set_editor_property('animation_mode', unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    crane.set_editor_property('relative_location', unreal.Vector(0, 0, 0))
    crane.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    crane.set_editor_property('relative_scale3d', unreal.Vector(SK_COMPONENT_SCALE, SK_COMPONENT_SCALE,
                                                                SK_COMPONENT_SCALE))
    crane.set_editor_property('component_tags', ['AnimatedCrane'])
    crane.set_editor_property('can_ever_affect_navigation', False)
    crane.set_collision_profile_name('NoCollision')
    # The selection and holes logic look at the building mesh; the crane only animates (and is hidden until built).
    crane.set_editor_property('visibility_based_anim_tick_option',
                              unreal.VisibilityBasedAnimTickOption.ONLY_TICK_POSE_WHEN_RENDERED)

    animated = add_component(blueprint, building_handle, unreal.BxpAnimatedCraneComponent, 'AnimatedCrane')
    animated.set_editor_property('m_built_building_mesh', base)
    animated.set_editor_property('m_work_cycles', [load(p) for p in CYCLES])

    # The copied hut wires its own variable into BP_InitBuildingExp (and SetUnitSubtype): that, not the pin, is the type.
    cdo = unreal.get_default_object(blueprint.generated_class())
    crane_type = getattr(unreal.BuildingExpansionType, 'BTX_RUS_CONSTRUCTION_CRANE')
    for prop in ('NewBuildingExpansionType', 'New Building Expansion Type'):
        try:
            log('variable %s before=%s' % (prop, cdo.get_editor_property(prop)))
            cdo.set_editor_property(prop, crane_type)
            log('variable %s after=%s' % (prop, cdo.get_editor_property(prop)))
            break
        except Exception as error:  # noqa: BLE001 - try the display spelling next
            log('variable %s: %r' % (prop, error))
    health, _ = bp_component(blueprint, 'Health')
    if health:
        # No damaged mesh: a health level swap would put the whole static crane back over the animated one.
        health.set_editor_property('HealthLevelsToNotifyOn', [])
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    save(blueprint)
    set_graph_pins(full)
    r = uecp('compile_blueprint', blueprint_path=BP_PATH)
    log('compile ' + json.dumps(r)[:400])
    log('BP saved=%s centre=%s' % (EAL.save_asset(BP_PATH, False), centre))
    blueprint = load(BP_PATH)
    for handle in SDS.k2_gather_subobject_data_for_blueprint(blueprint):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), blueprint)
        if obj is not None:
            log('  comp %s %s' % (obj.get_name(), obj.get_class().get_name()))


STEPS = [s.strip() for s in os.environ.get('CONSTRUCTION_CRANE_STEPS', 'meshes,bp').split(',') if s.strip()]
log('==== run steps=%s' % STEPS)
try:
    for step in STEPS:
        {'meshes': meshes, 'bp': bp}[step]()
    log('==== DONE')
except Exception as error:  # noqa: BLE001 - logged for the runner
    log('==== FAILED %r' % error)
    raise
