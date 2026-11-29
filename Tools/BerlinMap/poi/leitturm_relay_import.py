"""Leitturm relay assets for Ger_Berlin (owner pick A "Feldreparatur", 2026-11-29). Headless: -run=pythonscript -nullrhi.

Blender source: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinZooRadioBunker/Relay/
(relay_build.py -> Build/*.FBX + relay_layout.json; concepts in Concepts/v01).

Makes in /Game/RTS_Survival/Blueprints/Environment/Berlin/LeitturmRelay:
- SM_Berlin_LeitturmRelay: the repaired bunker (same pivot as SM_Berlin_ZooRadioBunker; UCX hulls from the FBX).
- SM_LTR_FlagPole, SM_LTR_PhonePole: props.
- SM_LTR_DShKRoofNest: SM_DShKPit without its earth berm (Relay/relay_roof_nest.py), set on the placed DShK pit on the
  roof (Rus_BXP_DShKPit instance; the turret is a child actor at the mesh origin, so the swap keeps it in place).
- MI_LTR_LampRed: red top lamp (child of BreakthroughShared/M_BF_LampGlass).
- BP_Berlin_RelayFlag: capture-only ASupplyPoint child. Forge flag up at the start, 1 m capture sphere 4 m up on the
  roof, so no unit ever captures it; Mission_Berlin_HoldRelay drives it with ForceCaptureByPlayer (0 = lower at the
  transfer start, 1 = German flag up at "data secured"). Flag materials copied from BP_SupplyPoint_TowerCrane.

    run()  -> dict (also logged as LTR_IMPORT ...)
"""
import unreal

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinZooRadioBunker/Relay/Build/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Berlin/LeitturmRelay'
SHARED = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/'
OW = '/Game/RTS_Survival/Blueprints/Environment/OderWarthe/Stations/Materials/'
ZRB = '/Game/RTS_Survival/Blueprints/Environment/Berlin/ZooRadioBunker/'
FLAG_MESH = '/Game/RTS_Survival/Blueprints/Environment/SupplyPoint/Meshes/SM_SupplyPoint_Flag'
CRANE_BP = '/Game/RTS_Survival/Blueprints/Environment/SupplyPoint/BP_SupplyPoint_TowerCrane'
LAMP_PARENT = SHARED + 'M_BF_LampGlass'

SLOT_MATERIALS = {   # FBX slot name prefix -> material
    'M_BF_SootedFortress_Concrete': SHARED + 'MI_BF_SootedFortress_UVTile',
    'M_BF_Crane_WornSteel': SHARED + 'M_BF_Crane_WornSteel',
    'DBK_Concrete_Rubble_Tile': ZRB + 'MI_ZRB_RubbleTile',
    'M_BF_Crane_PaintedSteel': SHARED + 'M_BF_Crane_PaintedSteel',
    'M_LTR_MastRed': OW + 'MI_OW_DF_RedPaint',
    'M_LTR_MastWhite': OW + 'MI_OW_DF_WhitePaint',
    'M_LTR_Cable': OW + 'MI_OW_DF_BlackPaint',
    'M_LTR_Lamp': HOME + '/MI_LTR_LampRed',
}
FLAG_POLE_HEIGHT = 720.0
FLAG_LOWERED_Z = 90.0          # flag bottom edge while lowered (local cm)
FLAG_HEIGHT = 95.0


def _find(path):
    for p in (path, path.rsplit('/', 1)[0] + '/' + path.rsplit('/', 1)[1]):
        a = unreal.load_asset(p)
        if a is not None:
            return a
    return None


def _save(asset):
    asset.modify()
    if not unreal.EditorLoadingAndSavingUtils.save_packages([asset.get_outermost()], False):
        raise RuntimeError('save failed ' + asset.get_path_name())
    rel = asset.get_outermost().get_name()[len('/Game/'):]
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + rel + '.uasset'
    if not unreal.Paths.file_exists(disk):
        raise RuntimeError('not on disk ' + disk)


def _import_mesh(name):
    """Legacy FBX: Interchange drops UCX hulls."""
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = ui.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('one_convex_hull_per_ucx', True)
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.filename = MODEL + name + '.FBX'
    task.destination_path = HOME
    task.destination_name = name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.options = ui
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    mesh = unreal.load_asset(HOME + '/' + name)
    if mesh is None:
        raise RuntimeError('import made nothing at ' + HOME + '/' + name)
    return mesh


def _lamp_instance():
    edit = unreal.MaterialEditingLibrary
    parent = unreal.load_asset(LAMP_PARENT)
    mi = unreal.load_asset(HOME + '/MI_LTR_LampRed')
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            'MI_LTR_LampRed', HOME, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    edit.set_material_instance_parent(mi, parent)
    edit.set_material_instance_vector_parameter_value(mi, 'BF_LampColor', unreal.LinearColor(1.0, 0.07, 0.03, 1.0))
    edit.set_material_instance_vector_parameter_value(mi, 'BF_LampGlassBase', unreal.LinearColor(0.25, 0.02, 0.01, 1.0))
    edit.update_material_instance(mi)
    _save(mi)
    return mi


def _assign(mesh):
    out = {}
    for index, slot in enumerate(mesh.get_editor_property('static_materials')):
        slot_name = str(slot.get_editor_property('material_slot_name'))
        key = next((k for k in SLOT_MATERIALS if slot_name.startswith(k)), None)
        if key is None:
            raise RuntimeError('no material for slot ' + slot_name + ' on ' + mesh.get_name())
        material = unreal.load_asset(SLOT_MATERIALS[key])
        if material is None:
            raise RuntimeError('missing material ' + SLOT_MATERIALS[key])
        mesh.set_material(index, material)
        out[slot_name] = material.get_name()
    if unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_num_uv_channels(mesh, 0) >= 2:
        mesh.set_editor_property('light_map_coordinate_index', 1)
    _save(mesh)
    return out


def _flag_bp(pole_mesh):
    path = HOME + '/BP_Berlin_RelayFlag'
    bp = unreal.load_asset(path)
    if bp is None:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property('parent_class', unreal.SupplyPoint)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset('BP_Berlin_RelayFlag', HOME, unreal.Blueprint, factory)
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    handles = sub.k2_gather_subobject_data_for_blueprint(bp)
    existing = {}
    root_handle = None
    for h in handles:
        d = sub.k2_find_subobject_data_from_handle(h)
        obj = lib.get_object(d)
        if obj is None:
            continue
        existing[obj.get_name().replace('_GEN_VARIABLE', '')] = (h, obj)
        if root_handle is None and isinstance(obj, unreal.SceneComponent):
            root_handle = h
    # the native root is SupplyPointRoot: attach under it
    for key in existing:
        if key.startswith('SupplyPointRoot'):
            root_handle = existing[key][0]
    made = {}
    for name, mesh in (('FlagPole', pole_mesh), ('Flag', unreal.load_asset(FLAG_MESH))):
        if name in existing:
            comp = existing[name][1]
        else:
            params = unreal.AddNewSubobjectParams(parent_handle=root_handle, new_class=unreal.StaticMeshComponent,
                                                  blueprint_context=bp)
            handle, fail = sub.add_new_subobject(params)
            if not fail.is_empty():
                raise RuntimeError('add component failed: ' + str(fail))
            sub.rename_subobject(handle, unreal.Text(name))
            comp = lib.get_object(sub.k2_find_subobject_data_from_handle(handle))
        comp.set_editor_property('static_mesh', mesh)
        comp.set_collision_profile_name('NoCollision')
        comp.set_editor_property('can_ever_affect_navigation', False)
        comp.set_editor_property('cast_shadow', True)
        made[name] = comp
    made['FlagPole'].set_editor_property('relative_location', unreal.Vector(0, 0, 0))
    # SM_SupplyPoint_Flag lies flat (x +-80, y -95..0): roll -90 stands it up, yaw 90 turns its width along Y, so the
    # hoist edge sits on the pole at y = 0 and the banner flies toward +Y (as on BP_OW_DFStation).
    made['Flag'].set_editor_property('relative_rotation', unreal.Rotator(-90.0, 0.0, 90.0))   # (roll, pitch, yaw)
    made['Flag'].set_editor_property('relative_location', unreal.Vector(0.0, 86.0, FLAG_LOWERED_Z))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    s = cdo.get_editor_property('supply_point_settings')
    s.set_editor_property('initial_owning_player', 2)
    s.set_editor_property('enemy_director', unreal.EnemyDirector.DIRECTOR_OF_FORGE)
    s.set_editor_property('enemy_can_capture', False)
    s.set_editor_property('capture_radius', 100.0)
    s.set_editor_property('capture_duration', 6.0)
    s.set_editor_property('capture_decay_duration', 20.0)
    s.set_editor_property('runs_supplies', False)
    s.set_editor_property('flag_raise_height', FLAG_POLE_HEIGHT - 12.0 - FLAG_HEIGHT - FLAG_LOWERED_Z)
    s.set_editor_property('progress_bar_offset', unreal.Vector(0, 0, 820))
    cdo.set_editor_property('supply_point_settings', s)
    crane = unreal.get_default_object(unreal.load_asset(CRANE_BP).generated_class())
    for prop in ('enemy_flag_materials', 'player_flag_materials'):
        cdo.set_editor_property(prop, crane.get_editor_property(prop))
    cdo.set_editor_property('flag_component_name', 'Flag')
    cdo.set_editor_property('flag_material_slot', 0)
    cdo.set_editor_property('tags', [unreal.Name('BerlinRelayFlag')])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    _save(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    s = cdo.get_editor_property('supply_point_settings')
    return {'bp': bp.get_path_name(),
            'components': sorted(existing.keys() | made.keys()),
            'enemy_director': str(s.get_editor_property('enemy_director')),
            'capture_radius': s.get_editor_property('capture_radius'),
            'runs_supplies': s.get_editor_property('runs_supplies'),
            'flag_raise_height': s.get_editor_property('flag_raise_height'),
            'enemy_flags': [str(k) for k in cdo.get_editor_property('enemy_flag_materials').keys()],
            'player_flags': [str(k) for k in cdo.get_editor_property('player_flag_materials').keys()]}


PIT_MESH = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Meshes/SM_DShKPit'


def _roof_nest():
    mesh = _import_mesh('SM_LTR_DShKRoofNest')
    pit = unreal.load_asset(PIT_MESH)
    # pit slots RL_Earth, RL_Timber, RL_Sandbag; the nest keeps the last two in the same order
    pit_slots = pit.get_editor_property('static_materials')
    nest_slots = mesh.get_editor_property('static_materials')
    if len(nest_slots) != len(pit_slots) - 1:
        raise RuntimeError('nest has %d slots, pit %d' % (len(nest_slots), len(pit_slots)))
    for index in range(len(nest_slots)):
        mesh.set_material(index, pit_slots[index + 1].get_editor_property('material_interface'))
    ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    ses.remove_collisions(mesh)
    ses.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    pit_body = pit.get_editor_property('body_setup')
    body = mesh.get_editor_property('body_setup')
    body.set_editor_property('collision_trace_flag', pit_body.get_editor_property('collision_trace_flag'))
    _save(mesh)
    # orientation check against the pit: the wood planks' centre must match (same pivot and frame)
    centres = []
    for m in (pit, mesh):
        found = None
        verts = []
        for sec in range(m.get_num_sections(0)):
            v, _t, _n, _uv, _tg = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(m, 0, sec)
            name = str(m.get_editor_property('static_materials')[sec].get_editor_property('material_slot_name'))                 if sec < len(m.get_editor_property('static_materials')) else ''
            if 'Wood' in name or 'Timber' in name:
                verts = v
        if verts:
            centres.append([round(sum(p.x for p in verts) / len(verts)), round(sum(p.y for p in verts) / len(verts)),
                            round(sum(p.z for p in verts) / len(verts))])
    box = mesh.get_bounding_box()
    return {'tris': mesh.get_num_triangles(0), 'wood_centre_pit_vs_nest': centres,
            'min': [round(v) for v in (box.min.x, box.min.y, box.min.z)],
            'max': [round(v) for v in (box.max.x, box.max.y, box.max.z)],
            'trace_flag': str(body.get_editor_property('collision_trace_flag'))}


def run(only=None):
    result = {}
    if only == 'nest':
        result['nest'] = _roof_nest()
        unreal.log('LTR_IMPORT ' + repr(result))
        return result
    _lamp_instance()
    for name in ('SM_Berlin_LeitturmRelay', 'SM_LTR_FlagPole', 'SM_LTR_PhonePole'):
        mesh = _import_mesh(name)
        mats = _assign(mesh)
        body = mesh.get_editor_property('body_setup')
        hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
        box = mesh.get_bounding_box()
        result[name] = {'tris': mesh.get_num_triangles(0), 'hulls': hulls, 'materials': mats,
                        'min': [round(v) for v in (box.min.x, box.min.y, box.min.z)],
                        'max': [round(v) for v in (box.max.x, box.max.y, box.max.z)]}
    if result['SM_Berlin_LeitturmRelay']['hulls'] == 0:
        raise RuntimeError('no UCX hulls on the relay mesh')
    result['flag'] = _flag_bp(unreal.load_asset(HOME + '/SM_LTR_FlagPole'))
    result['nest'] = _roof_nest()
    unreal.log('LTR_IMPORT ' + repr(result))
    return result


if __name__ == '__main__' or __name__ == 'leitturm_relay_import_main':
    pass
