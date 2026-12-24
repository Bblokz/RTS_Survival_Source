# Refinery "Zwilling" (concept B): imports the luffing crane meshes (export_twin/SM_RefTwin_*.fbx from
# _AssetSource/RefineryUnloadCrane/build_twin_cranes.py), creates BP_RefineryTwinUnloadStation (parent
# ARefineryTwinCraneUnloadStation) with the knuckle meshes of BP_RefineryUnloadStation plus the luffing crane, and sets
# it as Ger_Refinery_Truck's unload station class. BP_RefineryUnloadStation (one bay) stays as it is: hook it back
# with ue_hook_refinery_crane.py to return to one bay.
# Headless, on a build that has ARefineryTwinCraneUnloadStation (DebugGame):
#   UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
# Idempotent: re-imports over existing meshes and re-sets the properties.
import unreal

SRC = 'D:/UE5Projects/RTS_Survival/_AssetSource/RefineryUnloadCrane/export_twin'
DST = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerEco/OpelBlitz_Ref/UnloadCrane'
TRUCK = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerEco/OpelBlitz_Ref/Ger_Refinery_Truck'
SINGLE_BP = DST + '/BP_RefineryUnloadStation'
TWIN_NAME = 'BP_RefineryTwinUnloadStation'
STEEL = 'M_RefineryCrane_TankMetal'
MESHES = {
    'SM_RefTwin_LuffPedestal': STEEL,
    'SM_RefTwin_LuffHouse': 'MI_CraneTeam_LuffHouse',
    'SM_RefTwin_LuffBoom': STEEL,
    'SM_RefTwin_LuffJib': 'MI_CraneTeam_LuffJib',
    'SM_RefTwin_LuffTie': STEEL,
}
LUFF_PROPS = {
    'luff_pedestal_mesh': 'SM_RefTwin_LuffPedestal',
    'luff_house_mesh': 'SM_RefTwin_LuffHouse',
    'luff_boom_mesh': 'SM_RefTwin_LuffBoom',
    'luff_jib_mesh': 'SM_RefTwin_LuffJib',
    'luff_tie_mesh': 'SM_RefTwin_LuffTie',
}
# Carried over from the one-bay station (knuckle, portal, rope, grab, loads).
SHARED_PROPS = ['rail_mesh', 'turret_mesh', 'boom1_mesh', 'boom2_mesh', 'ram1_cylinder_mesh', 'ram1_rod_mesh',
                'ram2_cylinder_mesh', 'ram2_rod_mesh', 'rope_mesh', 'grab_head_mesh', 'jaw_mesh', 'crystal_mesh',
                'bar_mesh']
LOG = 'RTS_UNLOAD_IMPORT'


def log(msg):
    unreal.log_warning('%s %s' % (LOG, msg))


def find_asset(name):
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    flt = unreal.ARFilter(package_paths=['/Game'], recursive_paths=True)
    for data in reg.get_assets(flt):
        if str(data.asset_name) == name:
            return data.get_asset()
    return None


def import_mesh(name, material_name):
    task = unreal.AssetImportTask()
    task.filename = '%s/%s.fbx' % (SRC, name)
    task.destination_path = DST
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    task.save = False
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_materials = False
    opts.import_textures = False
    opts.import_as_skeletal = False
    opts.static_mesh_import_data.combine_meshes = True
    opts.static_mesh_import_data.auto_generate_collision = False
    opts.static_mesh_import_data.generate_lightmap_u_vs = True
    task.options = opts
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset('%s/%s' % (DST, name))
    mat = find_asset(material_name)
    if mesh and mat:
        mesh.set_material(0, mat)
    if mesh:
        box = mesh.get_bounding_box()
        log('mesh %s min=%s max=%s material=%s' % (name, box.min, box.max, mat.get_path_name() if mat else None))
    else:
        log('FAILED import %s' % name)
    return mesh


def make_twin_bp():
    single = unreal.load_asset(SINGLE_BP)
    single_cdo = unreal.get_default_object(single.generated_class())
    path = DST + '/' + TWIN_NAME
    bp = unreal.load_asset(path)
    if bp is None:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property('parent_class', unreal.RefineryTwinCraneUnloadStation)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(TWIN_NAME, DST, unreal.Blueprint, factory)
    cdo = unreal.get_default_object(bp.generated_class())
    for prop in SHARED_PROPS:
        value = single_cdo.get_editor_property(prop)
        if value is None:
            log('MISSING %s on %s' % (prop, SINGLE_BP))
        cdo.set_editor_property(prop, value)
    for prop, name in LUFF_PROPS.items():
        mesh = unreal.load_asset('%s/%s' % (DST, name))
        if mesh is None:
            log('MISSING mesh %s for %s' % (name, prop))
            continue
        cdo.set_editor_property(prop, mesh)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    log('twin bp %s bays=%d' % (bp.get_path_name(), len(cdo.get_editor_property('bay_settings'))))
    return bp


def hook_truck(bp):
    truck = unreal.load_asset(TRUCK)
    cdo = unreal.get_default_object(truck.generated_class())
    cdo.set_editor_property('m_unload_station_class', bp.generated_class())
    unreal.BlueprintEditorLibrary.compile_blueprint(truck)
    cdo = unreal.get_default_object(truck.generated_class())
    log('truck unload class = %s' % cdo.get_editor_property('m_unload_station_class'))
    return truck


meshes = [import_mesh(name, mat) for name, mat in MESHES.items()]
bp = make_twin_bp()
truck = hook_truck(bp)
for asset in [m for m in meshes if m] + [bp, truck]:
    ok = unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    log('saved %s %s' % (asset.get_path_name(), ok))
log('DONE')
