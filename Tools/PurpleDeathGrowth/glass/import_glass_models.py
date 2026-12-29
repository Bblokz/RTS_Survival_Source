"""Imports the meshes of the glass test and makes their flesh, bone and wound instances. Run by models_run.sh, without the graphics card.

PDG_MESHES=Crawler,Ram limits the meshes, PDG_STEPS=textures,materials,meshes the steps. Writes only to Tests/Glass/Meshes, /Textures and /Materials.
Slots that an instance of the glass materials belongs on get the engine's plain material; the glass job assigns those.
"""
import json
import os

import unreal

SRC = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/glass_test/models/"
HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/"
ROOT = HOME + "Tests/Glass"
MESHES, TEXTURES, MATS = ROOT + "/Meshes", ROOT + "/Textures", ROOT + "/Materials"
PARENT = HOME + "Materials/Organisms/M_PD_OrganismWet"
MODEL = HOME + "Materials/Organisms/MI_PD_NestBodyWet"
PLAIN = "/Engine/EngineMaterials/WorldGridMaterial"
NAMES = [n for n in os.environ.get("PDG_MESHES", "Crawler,CrawlerToday,Ram,Growth").split(",") if n]
STEPS = os.environ.get("PDG_STEPS", "textures,materials,meshes").split(",")
SLOTS = {"Crawler": ["Flesh", "Glass", "Bone"], "CrawlerToday": ["Flesh", "Bone"], "Ram": ["Flesh", "Plate", "Bone", "Wound"], "Growth": ["Flesh"]}
FILM = {"Crawler": 1.0, "CrawlerToday": 1.0, "Ram": 1.4, "Growth": 2.4}            # metres that one tile of the slime film covers
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
fails = []


def check(ok, what):
    if not ok:
        fails.append(what)
        unreal.log_error("PDG_FAIL " + what)
    return ok


def record(name):
    return json.load(open(SRC + "Work/SM_PDG_%s.json" % name))


def run_task(**values):
    task = unreal.AssetImportTask()
    for key, value in dict(automated=True, replace_existing=True, save=False, **values).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])


def textures(name):
    for kind in "NM":
        asset = "T_PDG_%s_%s" % (name, kind)
        run_task(filename=SRC + "Textures/%s.png" % asset, destination_path=TEXTURES, destination_name=asset)
        texture = unreal.load_asset(TEXTURES + "/" + asset)
        if check(texture, "texture " + asset):
            normal = kind == "N"
            texture.set_editor_property("srgb", False)
            texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if normal else unreal.TextureCompressionSettings.TC_MASKS)
            texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if normal else unreal.TextureGroup.TEXTUREGROUP_WORLD)
            check(eal.save_asset(TEXTURES + "/" + asset, False), "save " + asset)


def instance(name, slot):
    """A child of the wet master with the numbers of the nest, without its beat (these are standing models)."""
    asset, path = "MI_PDG_%s_%s" % (name, slot), "%s/MI_PDG_%s_%s" % (MATS, name, slot)
    if not eal.does_asset_exist(path):
        check(eal.duplicate_asset(MODEL, path), "copy " + asset)
    mi = unreal.load_asset(path)
    mel.set_material_instance_parent(mi, unreal.load_asset(PARENT))
    numbers = dict(SwellAmount=0.0, TipDelay=0.0, GlowStrength=1.0, BoneFromAlpha=1.0 if slot == "Bone" else 0.0,
                   FilmTiling=round(max(1.0, record(name)["uv"]["metres_per_uv"] / FILM[name]), 2))
    if slot == "Bone":
        numbers.update(HornRough=0.40)
    for key, value in numbers.items():
        mel.set_material_instance_scalar_parameter_value(mi, key, value)
        check(abs(mel.get_material_instance_scalar_parameter_value(mi, key) - value) < 1e-3, "%s %s" % (asset, key))
    for key, kind in (("NormalMap", "N"), ("MaskMap", "M")):
        mel.set_material_instance_texture_parameter_value(mi, key, unreal.load_asset("%s/T_PDG_%s_%s" % (TEXTURES, name, kind)))
    mel.update_material_instance(mi)
    check(eal.save_asset(path, False), "save " + asset)
    print("PDG instance %s %s" % (asset, numbers))


def options():
    o = unreal.FbxImportUI()
    for key, value in dict(automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True, import_as_skeletal=False,
                           import_materials=False, import_textures=False).items():
        o.set_editor_property(key, value)
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, import_uniform_scale=100.0, reorder_material_to_fbx_order=True,
                           normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        o.static_mesh_import_data.set_editor_property(key, value)
    return o


def mesh_asset(name):
    path = "%s/SM_PDG_%s" % (MESHES, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")      # the new importer ignores these options
    try:
        run_task(filename=SRC + "FBX/SM_PDG_%s.FBX" % name, destination_path=MESHES, destination_name="SM_PDG_" + name, options=options())
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mesh = unreal.load_asset(path)
    if not check(mesh, "mesh " + name):
        return
    slots = [str(m.material_slot_name) for m in mesh.static_materials]
    check(slots == SLOTS[name], "%s slots %s" % (name, slots))
    for index, slot in enumerate(slots):
        own = slot in ("Flesh", "Bone", "Wound")
        mesh.set_material(index, unreal.load_asset("%s/MI_PDG_%s_%s" % (MATS, name, slot) if own else PLAIN))
    unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
    check(eal.save_asset(path, False), "save mesh " + name)
    print("PDG mesh %s tris %d slots %s" % (name, mesh.get_num_triangles(0), slots))


for n in NAMES:
    if "textures" in STEPS:
        textures(n)
    if "materials" in STEPS:
        for s in SLOTS[n]:
            if s in ("Flesh", "Bone", "Wound"):
                instance(n, s)
    if "meshes" in STEPS:
        mesh_asset(n)
print("PDG_DONE fails=%d %s" % (len(fails), fails))
