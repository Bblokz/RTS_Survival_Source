"""Commandlet: M_WAR_Worn (one matt world-aligned earth picture x Tint) with its instances, and the mesh SM_WAR_StartRails from <WARSAW_START>/fbx."""
import os
import unreal
DIR = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Terrain"
MEL, EAL, TOOLS = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools()
bad = []
path = DIR + "/M_WAR_Worn"
if not EAL.does_asset_exist(path):
    mat = TOOLS.create_asset("M_WAR_Worn", DIR, unreal.Material, unreal.MaterialFactoryNew())
    def node(cls, x, y, **kw):
        n = MEL.create_material_expression(mat, getattr(unreal, "MaterialExpression" + cls), x, y)
        for k, w in kw.items():
            n.set_editor_property(k, w)
        return n
    pos, xy, scale = node("WorldPosition", -1100, 0), node("ComponentMask", -900, 0, r=True, g=True, b=False, a=False), node("Divide", -750, 0, const_b=170.0)
    MEL.connect_material_expressions(pos, "", xy, "")
    MEL.connect_material_expressions(xy, "", scale, "A")
    pic = node("TextureSample", -550, -150, texture=unreal.load_asset(DIR + "/Textures/T_WAR_DryMud_D"))
    MEL.connect_material_expressions(scale, "", pic, "UVs")
    tint, rough, mul = node("VectorParameter", -550, 60, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1)), node("ScalarParameter", -550, 260, parameter_name="Rough", default_value=0.92), node("Multiply", -250, -100)
    MEL.connect_material_expressions(pic, "RGB", mul, "A")
    MEL.connect_material_expressions(tint, "", mul, "B")
    MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    if not EAL.save_loaded_asset(mat, False):
        bad.append("M_WAR_Worn")
for name, tint, rough in (("MI_WAR_OldRail", (0.62, 0.36, 0.24), 0.78), ("MI_WAR_OldSleeper", (0.40, 0.32, 0.25), 0.95), ("MI_WAR_LooseSett", (0.95, 0.90, 0.84), 0.90)):
    p = DIR + "/" + name
    mi = unreal.load_asset(p) if EAL.does_asset_exist(p) else TOOLS.create_asset(name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(path))
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint, 1.0))
    MEL.set_material_instance_scalar_parameter_value(mi, "Rough", rough)
    MEL.update_material_instance(mi)
    if not EAL.save_loaded_asset(mi, False):
        bad.append(name)
ui = unreal.FbxImportUI()
for k, w in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False, import_animations=False).items():
    ui.set_editor_property(k, w)
for k, w in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, build_nanite=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS).items():
    ui.static_mesh_import_data.set_editor_property(k, w)
t = unreal.AssetImportTask()
for k, w in dict(filename=os.environ["WARSAW_START"] + "/fbx/SM_WAR_StartRails.fbx", destination_path=DIR + "/Meshes", destination_name="SM_WAR_StartRails", replace_existing=True, automated=True, save=False).items():
    t.set_editor_property(k, w)
t.options = ui
TOOLS.import_asset_tasks([t])
mesh = unreal.load_asset(DIR + "/Meshes/SM_WAR_StartRails")
for i, slot in enumerate(mesh.static_materials):
    mesh.set_material(i, unreal.load_asset(DIR + "/" + str(slot.material_slot_name)))
if not EAL.save_loaded_asset(mesh, False):
    bad.append("SM_WAR_StartRails")
box = mesh.get_bounding_box()
unreal.log_warning("WARSAW_START slots %s, box %s %s, not saved %s" % ([str(q.material_slot_name) for q in mesh.static_materials], box.min, box.max, bad))
