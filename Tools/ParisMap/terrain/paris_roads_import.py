"""Commandlet step: road textures, material instances and meshes from Saved/Paris/terrain/roads/fbx to .../Paris/Terrain/Roads.
Materials are children of Berlin's M_BerlinRoad (nothing of Berlin is changed). No collision, no navigation, Nanite off."""
import os
import unreal

SRC, TEX = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/roads/fbx", "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/texsrc"
DIR, BERLIN = "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain/Roads", "/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads"
EAL, MEL, TOOLS = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
TC, TG = unreal.TextureCompressionSettings, unreal.TextureGroup


def task(filename, folder, name, options=None):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=filename, destination_path=folder, destination_name=name, replace_existing=True, automated=True, save=False).items():
        t.set_editor_property(k, v)
    if options:
        t.options = options
    return t


TOOLS.import_asset_tasks([task("%s/T_ParisRoad_M_A_%s.png" % (TEX, s), DIR + "/Textures", "T_ParisRoad_M_A_" + s) for s in ("BC", "N", "M")])
for suf, comp, srgb, group in (("BC", TC.TC_DEFAULT, True, TG.TEXTUREGROUP_WORLD), ("N", TC.TC_NORMALMAP, False, TG.TEXTUREGROUP_WORLD_NORMAL_MAP),
                               ("M", TC.TC_MASKS, False, TG.TEXTUREGROUP_WORLD)):
    tex = unreal.load_asset("%s/Textures/T_ParisRoad_M_A_%s" % (DIR, suf))
    for k, v in (("compression_settings", comp), ("srgb", srgb), ("lod_group", group)):
        tex.set_editor_property(k, v)
    EAL.save_loaded_asset(tex, False)
for key, dark in (("M_A", 0.86), ("D_A", 0.72)):
    path = "%s/MI_ParisRoad_%s" % (DIR, key)
    if not EAL.does_asset_exist(path):
        EAL.duplicate_asset("%s/MI_BerlinRoad_%s" % (BERLIN, key), path)
    mi = unreal.load_asset(path)
    if key == "M_A":
        for p, suf in (("BaseColorMap", "BC"), ("NormalMap", "N"), ("MaskMap", "M")):
            MEL.set_material_instance_texture_parameter_value(mi, p, unreal.load_asset("%s/Textures/T_ParisRoad_M_A_%s" % (DIR, suf)))
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(dark, dark * 0.985, dark * 0.95, 1.0))
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi, False)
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
