"""Commandlet step: only new road meshes from Saved/Paris/terrain/roads_add/fbx to .../Paris/Terrain/Roads; materials and textures stay (run_roads_add.sh)."""
import os
import unreal

SRC, DIR = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/roads_add/fbx", "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain/Roads"
EAL, TOOLS = unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools()


def task(filename, folder, name, options=None):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=filename, destination_path=folder, destination_name=name, replace_existing=True, automated=True, save=False).items():
        t.set_editor_property(k, v)
    if options:
        t.options = options
    return t


ui = unreal.FbxImportUI()
for k, v in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False, import_animations=False).items():
    ui.set_editor_property(k, v)
for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, build_nanite=False,
                 normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
    ui.static_mesh_import_data.set_editor_property(k, v)
names = sorted(f[:-4] for f in os.listdir(SRC) if f.endswith(".fbx"))
TOOLS.import_asset_tasks([task("%s/%s.fbx" % (SRC, n), DIR + "/Meshes", n, ui) for n in names])
bad = 0
for n in names:
    mesh = unreal.load_asset("%s/Meshes/%s" % (DIR, n))
    slot = str(mesh.static_materials[0].material_slot_name)
    mi = unreal.load_asset("%s/%s" % (DIR, slot))
    bad += mi is None
    mesh.set_material(0, mi)
    EAL.save_loaded_asset(mesh, False)
box = unreal.load_asset("%s/Meshes/%s" % (DIR, names[0])).get_bounding_box()
unreal.log_warning("PARIS_ROADS " + " ".join(str(v) for v in (len(names), "meshes, without material", bad, "first box", box.min, box.max)))
