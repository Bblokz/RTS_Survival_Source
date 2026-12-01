"""Exports SM_Scorch_Fence_Concrete (+ corner) to FBX for the Blender debris / long-panel build, and reports materials."""
import unreal
OUT = 'D:/UE5Projects/RTS_Survival/Saved/WallChunks/ConcreteFence/export/'
MESHES = ['/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/Meshes/SM_Scorch_Fence_Concrete',
          '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/Meshes/SM_Scorch_Fence_Concrete_Corner']
for path in MESHES:
    mesh = unreal.load_asset(path)
    task = unreal.AssetExportTask()
    task.object = mesh
    task.filename = OUT + mesh.get_name() + '.fbx'
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    opts = unreal.FbxExportOption()
    opts.collision = False
    opts.level_of_detail = False
    task.options = opts
    ok = unreal.Exporter.run_asset_export_task(task)
    mats = [(m.material_slot_name, m.material_interface.get_path_name() if m.material_interface else None) for m in mesh.static_materials]
    body = mesh.get_editor_property('body_setup')
    agg = body.get_editor_property('agg_geom') if body else None
    unreal.log('FENCE_EXPORT %s ok=%s lods=%d tris=%s mats=%s boxes=%d convex=%d' % (
        mesh.get_name(), ok, mesh.get_num_lods(), unreal.EditorStaticMeshLibrary.get_number_verts(mesh, 0), mats,
        len(agg.get_editor_property('box_elems')) if agg else -1, len(agg.get_editor_property('convex_elems')) if agg else -1))
    for m in mesh.static_materials:
        mi = m.material_interface
        if mi:
            for p in ['BaseColor', 'Diffuse', 'Albedo']:
                pass
            try:
                tex = unreal.MaterialEditingLibrary.get_used_textures(mi)
                unreal.log('FENCE_EXPORT textures %s' % [t.get_path_name() for t in tex])
            except Exception as e:
                unreal.log('FENCE_EXPORT tex err %s' % e)
