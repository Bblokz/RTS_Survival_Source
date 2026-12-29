"""Editor commandlet Python: imports the travelling carriage of the Bofors with materials of its own."""
import unreal
D = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/Bofors40MM/TowCarriage"
S = "D:/UE5Projects/RTS_Survival/Source/Tools/TowFleet/bofors_carriage/SK_TW_Bofors_Carriage.fbx"
task = unreal.AssetImportTask()
for key, value in dict(filename=S, destination_path=D, destination_name="SK_TW_Bofors_Carriage", automated=True, replace_existing=True, save=False).items():
    task.set_editor_property(key, value)
ui = unreal.FbxImportUI()
for key, value in dict(import_mesh=True, import_as_skeletal=True, import_animations=False, import_materials=False, import_textures=False,
                       create_physics_asset=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_SKELETAL_MESH,
                       automated_import_should_detect_type=False).items():
    ui.set_editor_property(key, value)
ui.skeletal_mesh_import_data.set_editor_property("import_rotation", unreal.Rotator(0.0, 0.0, -90.0))
ui.skeletal_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
task.set_editor_property("options", ui)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
mesh = unreal.load_asset(D + "/SK_TW_Bofors_Carriage")
print("ZZ slots", [str(m.material_slot_name) for m in mesh.materials], "bounds", mesh.get_bounds().origin, mesh.get_bounds().box_extent)
m = unreal.SkeletonModifier(); m.set_skeletal_mesh(mesh)
for bone in m.get_all_bone_names():
    t = m.get_bone_transform(bone, True); print("ZZ", bone, t.translation, t.rotation.rotator(), t.scale3d)

# One material with the steel relief of the bunkers, three colours of it.
MEL, TOOLS, X = unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.MaterialProperty
STEEL = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/Textures/T_BF_Radar_FieldSteel_"
master = TOOLS.create_asset("M_BoforsCarriage", D, unreal.Material, unreal.MaterialFactoryNew())
master.set_editor_property("used_with_skeletal_mesh", True)
node = lambda kind, x, y: MEL.create_material_expression(master, kind, x, y)


def texture(name, kind, y):
    sample = node(unreal.MaterialExpressionTextureSample, -900, y)
    sample.set_editor_property("texture", unreal.load_asset(STEEL + name))
    sample.set_editor_property("sampler_type", kind)
    MEL.connect_material_expressions(uv, "", sample, "UVs")
    return sample


def scalar(name, value, y):
    made = node(unreal.MaterialExpressionScalarParameter, -900, y)
    made.set_editor_property("parameter_name", name); made.set_editor_property("default_value", value)
    return made


def times(a, a_pin, b, b_pin, x, y):
    made = node(unreal.MaterialExpressionMultiply, x, y)
    MEL.connect_material_expressions(a, a_pin, made, "A"); MEL.connect_material_expressions(b, b_pin, made, "B")
    return made


uv = node(unreal.MaterialExpressionTextureCoordinate, -1200, 0)
uv.set_editor_property("u_tiling", 2.0); uv.set_editor_property("v_tiling", 2.0)
base = texture("BaseColor", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -300)
normal = texture("NormalDX", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 0)
orm = texture("ORM", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS if unreal.load_asset(STEEL + "ORM").get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_MASKS else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, 300)
grey = node(unreal.MaterialExpressionDesaturation, -600, -300)
MEL.connect_material_expressions(base, "RGB", grey, "")
tint = node(unreal.MaterialExpressionVectorParameter, -900, -550)
tint.set_editor_property("parameter_name", "Tint")
MEL.connect_material_property(times(grey, "", tint, "", -300, -400), "", X.MP_BASE_COLOR)
MEL.connect_material_property(normal, "RGB", X.MP_NORMAL)
MEL.connect_material_property(orm, "R", X.MP_AMBIENT_OCCLUSION)
MEL.connect_material_property(times(orm, "G", scalar("RoughnessScale", 1.0, 550), "", -300, 400), "", X.MP_ROUGHNESS)
MEL.connect_material_property(scalar("Metallic", 0.0, 650), "", X.MP_METALLIC)
MEL.recompile_material(master)
slots = list(mesh.materials)
for index, (name, colour, rough, metal) in enumerate((("Steel", (1.55, 1.75, 0.93, 1.0), 1.0, 0.0), ("Rubber", (0.42, 0.41, 0.4, 1.0), 1.3, 0.0), ("DarkMetal", (0.7, 0.7, 0.72, 1.0), 0.8, 0.6))):
    made = TOOLS.create_asset("MI_BoforsCarriage_" + name, D, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(made, master)
    MEL.set_material_instance_vector_parameter_value(made, "Tint", unreal.LinearColor(*colour))
    MEL.set_material_instance_scalar_parameter_value(made, "RoughnessScale", rough)
    MEL.set_material_instance_scalar_parameter_value(made, "Metallic", metal)
    assert str(slots[index].material_slot_name) == name
    slots[index].material_interface = made
mesh.set_editor_property("materials", slots)
for asset in unreal.EditorAssetLibrary.list_assets(D):
    print("ZZ made", asset, unreal.EditorAssetLibrary.save_asset(asset, False))
