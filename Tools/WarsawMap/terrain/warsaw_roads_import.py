"""Commandlet step: road materials and meshes from <gen>/roads/fbx to .../Warsaw/Terrain/Roads (run_roads.sh). Environment: WARSAW_ROADS = the folder.
Materials are copies of Berlin's instances (nothing of Berlin is changed). No collision, no navigation, Nanite off."""
import os
import unreal

SRC = os.environ["WARSAW_ROADS"] + "/fbx"
DIR, BERLIN = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Terrain/Roads", "/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads"
EAL, MEL, TOOLS = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
TEX, TC, TG = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/terrain/texsrc", unreal.TextureCompressionSettings, unreal.TextureGroup         # warsaw_road_textures.py
kinds = (("BC", "BaseColorMap", TC.TC_DEFAULT, True, TG.TEXTUREGROUP_WORLD), ("N", "NormalMap", TC.TC_NORMALMAP, False, TG.TEXTUREGROUP_WORLD_NORMAL_MAP), ("M", "MaskMap", TC.TC_MASKS, False, TG.TEXTUREGROUP_WORLD))
for suffix, *_ in kinds:
    task = unreal.AssetImportTask()
    for k, v in dict(filename="%s/T_WAR_Road_M_A_%s.png" % (TEX, suffix), destination_path=DIR + "/Textures", destination_name="T_WAR_Road_M_A_" + suffix, replace_existing=True, automated=True, save=False).items():
        task.set_editor_property(k, v)
    TOOLS.import_asset_tasks([task])
for suffix, _, comp, srgb, group in kinds:
    tex = unreal.load_asset("%s/Textures/T_WAR_Road_M_A_%s" % (DIR, suffix))
    for k, v in (("compression_settings", comp), ("srgb", srgb), ("lod_group", group)):
        tex.set_editor_property(k, v)
    if not EAL.save_loaded_asset(tex, False):
        raise SystemExit(unreal.log_error("WARSAW_ROADS texture not saved " + suffix))
for key, tint in (("M_A", (0.95, 0.89, 0.78)), ("D_A", (0.73, 0.675, 0.575))):          # setts about 20 points darker than their verge
    path = "%s/MI_WAR_Road_%s" % (DIR, key)
    if not EAL.does_asset_exist(path):
        EAL.duplicate_asset("%s/MI_BerlinRoad_%s" % (BERLIN, key), path)
    mi = unreal.load_asset(path)
    if key == "M_A":
        for suffix, pin, *_ in kinds:
            MEL.set_material_instance_texture_parameter_value(mi, pin, unreal.load_asset("%s/Textures/T_WAR_Road_M_A_%s" % (DIR, suffix)))
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint, 1.0))
    MEL.update_material_instance(mi)
    if not EAL.save_loaded_asset(mi, False):
        unreal.log_error("WARSAW_ROADS material not saved " + path)
        raise SystemExit("files are held by another process: nothing else is tried")      # every further file would block 5 s
if os.environ.get("WARSAW_ROADS_ONLY") == "materials":
    raise SystemExit(unreal.log_warning("WARSAW_ROADS materials saved, meshes left alone"))
ui = unreal.FbxImportUI()
for k, v in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False, import_animations=False).items():
    ui.set_editor_property(k, v)
for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, build_nanite=False,
                 normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
    ui.static_mesh_import_data.set_editor_property(k, v)
tasks, names = [], sorted(f[:-4] for f in os.listdir(SRC) if f.endswith(".fbx"))
for n in names:
    t = unreal.AssetImportTask()
    for k, v in dict(filename="%s/%s.fbx" % (SRC, n), destination_path=DIR + "/Meshes", destination_name=n, replace_existing=True, automated=True, save=False).items():
        t.set_editor_property(k, v)
    t.options = ui
    tasks.append(t)
TOOLS.import_asset_tasks(tasks)
bad, unsaved = 0, 0
for n in names:
    mesh = unreal.load_asset("%s/Meshes/%s" % (DIR, n))
    mi = unreal.load_asset("%s/%s" % (DIR, str(mesh.static_materials[0].material_slot_name)))
    bad += mi is None
    mesh.set_material(0, mi)
    unsaved += not EAL.save_loaded_asset(mesh, False)
box = unreal.load_asset("%s/Meshes/%s" % (DIR, names[0])).get_bounding_box()
unreal.log_warning("WARSAW_ROADS %d meshes, without material %d, not saved %d, first box %s %s" % (len(names), bad, unsaved, box.min, box.max))
