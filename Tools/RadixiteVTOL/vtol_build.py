"""Imports the drop planes' radixite VTOL engine meshes and puts them on the four drop-plane Blueprints.

Meshes come from D:/Blender/BlenderProjects/BlenderTanks/Planes/RadixiteVTOL/Model (prod_build.py): one static mesh per
plane holding both engines, origin on the tilt axis. Creates the glow / amber material instances, imports into fresh
assets (no collision, no Nanite), checks the bounds against build_report.json (catches unit or axis flips), then adds
a UAircraftVtolEnginesComponent with the mesh and pivot to each Blueprint and compiles + saves them.

First run bake_rotors.py in Blender, exhaust_recipe.py with Python, vtol_materials.py in Unreal,
then RTS.ImpactVfx.BuildFromRecipe <project>/Saved/RadixiteVTOL/jets.json in the Development editor.
Run headless with the built editor: run_vtol_py.sh vtol_build.py   (needs the RTS_Survival module with the component)
"""
import json

import unreal

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/Planes/RadixiteVTOL/Model'
FOLDER = '/Game/RTS_Survival/Blueprints/Aircraft/RadixiteVtolEngines'
GLASS_PARENT = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Refinery/Kaskade/M_SD_RadixiteGlass'
CRYSTAL = '/Game/RTS_Survival/Blueprints/Resources/Crystals/Textures/MI_Crystal1'
M_PE8 = '/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/PE8Bomber/Material/M_PE8'
M_JU390 = '/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/JU390B/Materials/M_JU390'
AIRCRAFT = '/Game/RTS_Survival/Blueprints/Aircraft/'
BOUNDS_TOLERANCE_CM = 1.0

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary

PLANES = {
    'SM_PE8_VtolEngines': dict(
        skin=M_PE8, third='Crystal',
        plane='PE8', nozzle=(-92.04, 124, 0), attach_component='Frame', attach_bone='None',
        blueprints=['RusAircraft/PE8Bomber/Rus_PE8_Aircraft_Transport', 'DropShips/BP_DropShip_Rus_PE8']),
    'SM_JU390_VtolEngines': dict(
        skin=M_JU390, third='Amber',
        plane='JU390', nozzle=(-20, 120, 0), attach_component='None', attach_bone='B_Frame',
        blueprints=['GerAircraft/JU390B/Ger_Aircraft_JU390B_AirborneUnarmed',
                    'GerAircraft/JU390B/Ger_Aircraft_JU390B_Airbrone']),
}


def log(*parts):
    unreal.log('RTS_VTOL ' + ' '.join(str(p) for p in parts))


def make_instance(name, vectors, scalars):
    path = FOLDER + '/' + name
    if EAL.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = TOOLS.create_asset(name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', unreal.load_asset(GLASS_PARENT))
    mel = unreal.MaterialEditingLibrary
    for key, value in vectors.items():
        mel.set_material_instance_vector_parameter_value(mi, key, unreal.LinearColor(*value))
    for key, value in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, key, value)
    mel.update_material_instance(mi)
    assert EAL.save_asset(path, only_if_is_dirty=False)
    return mi


def engine_skin(spec):
    parent = unreal.load_asset(spec['skin'])
    if spec['plane'] != 'PE8':
        return parent
    # The original intake bowl faces into the pod. Show its inner wall behind the moving blades.
    name = 'MI_VTOL_PE8_Duct'
    path = FOLDER + '/' + name
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(
        name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', parent)
    overrides = mi.get_editor_property('base_property_overrides')
    overrides.set_editor_property('override_two_sided', True)
    overrides.set_editor_property('two_sided', True)
    mi.set_editor_property('base_property_overrides', overrides)
    unreal.MaterialEditingLibrary.update_material_instance(mi)
    assert EAL.save_loaded_asset(mi, False)
    return mi


def import_options(uniform_scale):
    options = unreal.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_materials = False
    options.import_textures = False
    data = options.static_mesh_import_data
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('build_nanite', False)
    data.set_editor_property('import_uniform_scale', uniform_scale)
    return options


def import_mesh(name, uniform_scale):
    path = FOLDER + '/' + name
    if EAL.does_asset_exist(path):
        # Fresh asset every time: repeated reimports over an existing mesh have saved broken builds here before.
        EAL.delete_asset(path)
    task = unreal.AssetImportTask()
    task.filename = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'RadixiteVTOL/' + name + '.fbx'
    task.destination_path = FOLDER
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    task.options = import_options(uniform_scale)
    TOOLS.import_asset_tasks([task])
    mesh = unreal.load_asset(path)
    if mesh is None:
        raise RuntimeError('import produced nothing for ' + name)
    return mesh


def bounds(mesh):
    box = mesh.get_bounding_box()
    return [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z]


def expected_bounds(report):
    lo, hi = report['bounds_min'], report['bounds_max']
    # Blender metres -> UE centimetres; Blender +Y is UE -Y (the engines are mirrored, so Y only swaps sign).
    return [lo[0] * 100, -hi[1] * 100, lo[2] * 100, hi[0] * 100, -lo[1] * 100, hi[2] * 100]


def import_checked(name, report):
    mesh = import_mesh(name, 1.0)
    got, want = bounds(mesh), expected_bounds(report)
    span_got, span_want = got[4] - got[1], want[4] - want[1]
    if abs(span_got - span_want) > BOUNDS_TOLERANCE_CM and span_got > 0:
        scale = span_want / span_got
        log(name, 'span', round(span_got, 2), 'want', round(span_want, 2), '-> reimport at scale', round(scale, 4))
        mesh = import_mesh(name, scale)
        got = bounds(mesh)
    ok = all(abs(a - b) <= BOUNDS_TOLERANCE_CM for a, b in zip(got, want))
    log(name, 'bounds', [round(v, 1) for v in got], 'expected', [round(v, 1) for v in want], 'match', ok)
    if not ok:
        raise RuntimeError('bounds mismatch for %s (axis or unit flip): got %s want %s' % (name, got, want))
    return mesh


def finish_mesh(mesh, slot_materials):
    slots = [str(m.material_slot_name) for m in mesh.static_materials]
    log(mesh.get_name(), 'slots', slots)
    for index, slot in enumerate(slots):
        if slot not in slot_materials:
            raise RuntimeError('unexpected slot %s on %s' % (slot, mesh.get_name()))
        mesh.set_material(index, slot_materials[slot])
    settings = mesh.get_editor_property('nanite_settings')
    settings.enabled = False
    unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, settings, apply_changes=True)
    body = mesh.get_editor_property('body_setup')
    if body is not None:
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    assert EAL.save_asset(mesh.get_path_name().split('.')[0], only_if_is_dirty=False)


def bp_component_of_class(bp, cls):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None and isinstance(obj, cls):
            return obj
    return None


def add_engines_component(bp_path, mesh, report, spec):
    bp = unreal.load_asset(AIRCRAFT + bp_path)
    if bp is None:
        raise RuntimeError('missing blueprint ' + bp_path)
    component = bp_component_of_class(bp, unreal.AircraftVtolEnginesComponent)
    if component is None:
        root = SDS.k2_gather_subobject_data_for_blueprint(bp)[0]
        params = unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.AircraftVtolEnginesComponent,
                                              blueprint_context=bp)
        handle, fail = SDS.add_new_subobject(params)
        if not fail.is_empty():
            raise RuntimeError('adding the engines component to %s failed: %s' % (bp_path, fail))
        SDS.rename_subobject(handle, unreal.Text('VtolEnginesTilt'))
        component = SLIB.get_object(SLIB.get_data(handle))
    pivot = report['pivot_ue_cm']
    mount = unreal.AircraftVtolEnginesMount()
    mount.import_text('(EnginesMesh="%s",PivotLocation=(X=%f,Y=%f,Z=%f),AttachComponentName="%s",AttachBoneName="%s")'
                      % (mesh.get_path_name(), pivot[0], pivot[1], pivot[2], spec['attach_component'],
                         spec['attach_bone']))
    mount.set_editor_property('ExhaustSystem', spec['exhaust'])
    mount.set_editor_property('Nozzle', unreal.Vector(*spec['nozzle']))
    component.set_editor_property('Mount', mount)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = EAL.save_asset(AIRCRAFT + bp_path, only_if_is_dirty=False)
    assert saved
    readback = component.get_editor_property('Mount')
    log(bp_path, 'component', component.get_name(), 'mesh', readback.get_editor_property('EnginesMesh').get_name(),
        'pivot', readback.get_editor_property('PivotLocation'), 'saved', saved)


def main():
    with open(MODEL + '/build_report.json', encoding='utf-8') as handle:
        reports = {entry['mesh']: entry for entry in json.load(handle)}
    glow = make_instance('MI_VTOL_RadixiteGlow', {'GlowColor': (0.06, 0.95, 0.14, 1.0), 'GlassColor': (0.02, 0.30, 0.05, 1.0)},
                         {'GlowBase': 1.3, 'GlowRim': 1.6, 'GlowStrength': 3.0})
    amber = make_instance('MI_VTOL_RadixiteAmber', {'GlowColor': (1.0, 0.45, 0.06, 1.0), 'GlassColor': (0.55, 0.22, 0.03, 1.0)},
                          {'GlowBase': 0.9, 'GlowRim': 1.3, 'GlowStrength': 2.0})
    crystal = unreal.load_asset(CRYSTAL)
    for name, spec in PLANES.items():
        report = reports[name]
        spec['exhaust'] = unreal.load_asset(FOLDER + '/NS_VTOL_' + spec['plane'])
        rotor = unreal.load_asset(FOLDER + '/M_VTOL_Rotor_' + spec['plane'])
        assert rotor and spec['exhaust']
        vat_name = name + '_VAT'
        path = FOLDER + '/' + vat_name
        mesh = unreal.load_asset(path) if EAL.does_asset_exist(path) else import_checked(vat_name, report)
        assert unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_num_uv_channels(mesh, 0) >= 2
        assert 'Rotor' in [str(m.material_slot_name) for m in mesh.static_materials]
        third = crystal if spec['third'] == 'Crystal' else amber
        finish_mesh(mesh, {'Skin': engine_skin(spec), 'Glow': glow, spec['third']: third, 'Rotor': rotor})
        for bp_path in spec['blueprints']:
            add_engines_component(bp_path, mesh, report, spec)
    log('DONE')


main()
