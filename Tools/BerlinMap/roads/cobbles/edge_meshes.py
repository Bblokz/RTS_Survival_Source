"""Imports the road pieces with the edge colour (same settings as rd_ue_build.import_meshes)."""
import os
import unreal as ue
ROAD = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads"
def import_fbx(folder, directory, names=None):
    tasks = []
    for fn in sorted(os.listdir(folder)):
        if not fn.endswith(".fbx") or (names is not None and fn[:-4] not in names): continue
        ui = ue.FbxImportUI()
        for k, v in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False,
                         import_animations=False).items(): ui.set_editor_property(k, v)
        for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, build_nanite=True,
                         normal_import_method=ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                         vertex_color_import_option=ue.VertexColorImportOption.REPLACE).items():
            ui.static_mesh_import_data.set_editor_property(k, v)
        t = ue.AssetImportTask()
        for k, v in dict(filename=folder + "/" + fn, destination_path=directory, destination_name=fn[:-4],
                         replace_existing=True, automated=True, save=False, options=ui).items(): t.set_editor_property(k, v)
        tasks.append(t)
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    return {t.destination_name: ue.load_asset(f"{directory}/{t.destination_name}") for t in tasks}
def slots(mesh):
    return [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
def facts(mesh):
    b = mesh.get_bounding_box(); s = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    return (mesh.get_num_triangles(0), tuple(round(x, 1) for v in (b.min, b.max) for x in (v.x, v.y, v.z)), slots(mesh),
            s.get_nanite_settings(mesh).get_editor_property("enabled"), s.get_collision_complexity(mesh) if hasattr(s, "get_collision_complexity") else None)
