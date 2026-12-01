"""Military concrete walls, own assets (2026-12-01, same job as import_fence_assets.py):
- SM_ScorchMilWall_Debris_0..7: debris cut from SM_Scorch_MilitaryWalls1 in Blender
  (D:/Blender/BlenderProjects/BlenderTanks/ScorchMilWallDebris/).
- SM_Scorch_MilitaryWalls1_Long: three walls in a row, so BP_Dest_Military_ConcreteFence_2 runs at scale 1 instead of
  one wall stretched X x3 (stretched holes and texture).
Run in an editor or commandlet with NO map open that places these walls (placed instances would keep stale values).
"""
import unreal

SRC = 'D:/UE5Projects/RTS_Survival/Saved/WallChunks/ConcreteFence/debris_out_mil/'
CONCRETE = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/'
DEBRIS_DIR = CONCRETE + 'Holes/Debris'
MESH_DIR = CONCRETE + 'Meshes'
CONCRETE_MATERIAL = '/Game/RTS_Survival/Meshes/Debris/ScorchedCity/Materials/M_ScorchAtlas'
SOURCE = MESH_DIR + '/SM_Scorch_MilitaryWalls1'
WALL_2 = CONCRETE + 'BP_Dest_Military_ConcreteFence_2'
EAL = unreal.EditorAssetLibrary
SML = unreal.EditorStaticMeshLibrary


def import_fbx(filename, folder, name):
    task = unreal.AssetImportTask()
    task.filename = SRC + filename
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.import_animations = False
    ui.static_mesh_import_data.combine_meshes = True
    ui.static_mesh_import_data.auto_generate_collision = False
    ui.static_mesh_import_data.generate_lightmap_u_vs = False
    ui.static_mesh_import_data.import_uniform_scale = 1.0
    task.options = ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return unreal.load_asset(folder + '/' + name)


def report(mesh):
    bb = mesh.get_bounding_box()
    unreal.log('MILWALL_IMPORT %s bounds %s..%s slots %s' % (
        mesh.get_name(), bb.min, bb.max, [str(m.material_slot_name) for m in mesh.static_materials]))


def run():
    source = unreal.load_asset(SOURCE)
    concrete = unreal.load_asset(CONCRETE_MATERIAL)
    for i in range(8):
        mesh = import_fbx('SM_ScorchMilWall_Debris_%d.fbx' % i, DEBRIS_DIR, 'SM_ScorchMilWall_Debris_%d' % i)
        for slot in range(len(mesh.static_materials)):
            mesh.set_material(slot, concrete)
        report(mesh)
        EAL.save_loaded_asset(mesh, False)
    long_mesh = import_fbx('SM_Scorch_MilitaryWalls1_Long.fbx', MESH_DIR, 'SM_Scorch_MilitaryWalls1_Long')
    # Same slots as the source wall (concrete, barbed wire), same materials.
    for slot, entry in enumerate(source.static_materials):
        if slot < len(long_mesh.static_materials):
            long_mesh.set_material(slot, entry.material_interface)
    long_mesh.set_editor_property('nanite_settings', source.get_editor_property('nanite_settings'))
    SML.remove_collisions(long_mesh)
    SML.add_simple_collisions(long_mesh, unreal.ScriptingCollisionShapeType.BOX)
    report(long_mesh)
    EAL.save_loaded_asset(long_mesh, False)

    bp = unreal.load_asset(WALL_2)
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(bp):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if not isinstance(obj, unreal.StaticMeshComponent) or obj.get_name() not in ('StaticMesh', 'StaticMesh_GEN_VARIABLE'):
            continue
        if unreal.SubobjectDataBlueprintFunctionLibrary.is_inherited_component(data):
            unreal.log_error('MILWALL_IMPORT FAIL StaticMesh of %s is inherited' % WALL_2)
            return
        obj.set_editor_property('static_mesh', long_mesh)
        obj.set_editor_property('relative_scale3d', unreal.Vector(1.0, 1.0, 1.0))
        unreal.log('MILWALL_IMPORT %s StaticMesh -> %s scale 1' % (bp.get_name(), long_mesh.get_name()))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.log('MILWALL_IMPORT saved %s %s' % (bp.get_name(), EAL.save_loaded_asset(bp, False)))


run()
