"""PostApo concrete fences, own assets (2026-12-01):
- SM_ScorchFence_Debris_0..7: debris cut from SM_Scorch_Fence_Concrete in Blender
  (D:/Blender/BlenderProjects/BlenderTanks/ScorchFenceDebris/build_scorch_fence_debris.py), used for shell-hole pieces,
  breach debris, rubble and the crumble on death.
- SM_Scorch_Fence_Concrete_Long: three real panels in a row (build_scorch_fence_long.py), so BP_Dest_PostApo_ConcreteFenceLong
  runs at scale 1 instead of one panel stretched Y x3 (holes were stretched 3:1, the texture too).
Then the Long Blueprint's StaticMesh template gets the new mesh at scale 1.
Run inside an editor (berlin_editor_server request, or -ExecCmds py); saves the assets it touches.
"""
import unreal

SRC = 'D:/UE5Projects/RTS_Survival/Saved/WallChunks/ConcreteFence/debris_out/'
CONCRETE = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/'
DEBRIS_DIR = CONCRETE + 'Holes/Debris'
MESH_DIR = CONCRETE + 'Meshes'
MATERIAL = '/Game/RTS_Survival/Meshes/Debris/ScorchedCity/Materials/M_ScorchAtlas'
SOURCE_PANEL = MESH_DIR + '/SM_Scorch_Fence_Concrete'
LONG_BP = CONCRETE + 'BP_Dest_PostApo_ConcreteFenceLong'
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
    mesh = unreal.load_asset(folder + '/' + name)
    material = unreal.load_asset(MATERIAL)
    for slot in range(len(mesh.static_materials)):
        mesh.set_material(slot, material)
    return mesh


def report(mesh):
    bb = mesh.get_bounding_box()
    unreal.log('FENCE_IMPORT %s bounds %s..%s verts %d slots %s' % (
        mesh.get_name(), bb.min, bb.max, SML.get_number_verts(mesh, 0),
        [str(m.material_slot_name) for m in mesh.static_materials]))


def run():
    source = unreal.load_asset(SOURCE_PANEL)
    nanite = source.get_editor_property('nanite_settings')
    for i in range(8):
        mesh = import_fbx('SM_ScorchFence_Debris_%d.fbx' % i, DEBRIS_DIR, 'SM_ScorchFence_Debris_%d' % i)
        report(mesh)
        EAL.save_loaded_asset(mesh, False)
    long_mesh = import_fbx('SM_Scorch_Fence_Concrete_Long.fbx', MESH_DIR, 'SM_Scorch_Fence_Concrete_Long')
    long_mesh.set_editor_property('nanite_settings', nanite)
    SML.remove_collisions(long_mesh)
    # One box: the run is a straight 20 cm wall (posts and slab share the bounds' thickness).
    SML.add_simple_collisions(long_mesh, unreal.ScriptingCollisionShapeType.BOX)
    long_mesh.get_editor_property('body_setup').set_editor_property(
        'collision_trace_flag', source.get_editor_property('body_setup').get_editor_property('collision_trace_flag'))
    report(long_mesh)
    EAL.save_loaded_asset(long_mesh, False)

    bp = unreal.load_asset(LONG_BP)
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(bp):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if not isinstance(obj, unreal.StaticMeshComponent) or obj.get_name() not in ('StaticMesh', 'StaticMesh_GEN_VARIABLE'):
            continue
        inherited = unreal.SubobjectDataBlueprintFunctionLibrary.is_inherited_component(data)
        if inherited:
            unreal.log_error('FENCE_IMPORT FAIL StaticMesh of %s is inherited: not editing the parent' % LONG_BP)
            return
        obj.set_editor_property('static_mesh', long_mesh)
        obj.set_editor_property('relative_scale3d', unreal.Vector(1.0, 1.0, 1.0))
        unreal.log('FENCE_IMPORT %s StaticMesh -> %s scale %s' % (bp.get_name(), long_mesh.get_name(),
                                                                  obj.get_editor_property('relative_scale3d')))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.log('FENCE_IMPORT saved %s %s' % (bp.get_name(), EAL.save_loaded_asset(bp, False)))


run()
