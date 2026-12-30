"""Orchestrator only. Creates seven new assets in PurpleDeath/Merge/Art."""
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

import unreal as ue

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cut_grafts import WORK, build

FOLDER = "/Game/RTS_Survival/Units/PurpleDeath/Merge/Art"
GROWTH = "/Game/RTS_Survival/Environment/PurpleDeathGrowth"
SPECIMEN = GROWTH + "/Tests/Glass/M_PDG_SpecimenGlass"
NORMAL = "/Game/RTS_Survival/Units/PurpleDeath/Crawler/T_PD_Crawler_N"
SOUNDS = ("S_PD_Lancet_Strike", "S_PD_NestClench", "S_PD_NestClenchDeep", "S_PD_VehicleFreed",
          "S_PD_Lancet_Warning", "S_PD_CordSnap", "Att_PD_Single")
SKIN, GLASS, TELL = "M_PDMerge_SkinAndClaw", "MI_PDMerge_SpecimenGlass", "M_PDMerge_Tell"
MESH, LABEL = "SM_PDMerge_CrawlerGraft", "PAL_PDMerge_Graft"
BAKED, ATLAS = "M_PDMerge_BakedGraft", "T_PDMerge_ThreadBake"
NAMES = (SKIN, GLASS, TELL, MESH, LABEL, BAKED, ATLAS)
EAL, MEL = ue.EditorAssetLibrary, ue.MaterialEditingLibrary
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
MP = ue.MaterialProperty


def require(value, message):
    if not value:
        raise RuntimeError("PDMerge graft: " + message)
    return value


def create(name, cls, factory):
    path = FOLDER + "/" + name
    require(not EAL.does_asset_exist(path), "already exists " + path)
    return require(TOOLS.create_asset(name, FOLDER, cls, factory), "creation failed " + path)


def node(mat, kind, x, y, **props):
    value = MEL.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
    for key, prop in props.items():
        value.set_editor_property(key, prop)
    return value


def wire(src, channel, dest, pin):
    require(MEL.connect_material_expressions(src, channel, dest, pin), f"material pin {channel} to {pin}")


def output(src, channel, prop):
    require(MEL.connect_material_property(src, channel, prop), f"material output {prop}")


def custom(mat, description, code, sources, output_type, x, y):
    pins = []
    for name, _, _ in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    value = node(mat, "Custom", x, y, code=code, output_type=output_type, inputs=pins, description=description)
    for name, expr, channel in sources:
        wire(expr, channel, value, name)
    return value


def skin(normal_texture):
    mat = create(SKIN, ue.Material, ue.MaterialFactoryNew())
    color = node(mat, "VertexColor", -780, 0)
    basis = node(mat, "TextureSample", -780, -280, texture=normal_texture,
                 sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    f3 = ue.CustomMaterialOutputType.CMOT_FLOAT3
    shade = custom(mat, "Ivory on the two talons", "return lerp(float3(.105,.040,.126), float3(.46,.35,.23), Horn);",
                   [("Horn", color, "R")], f3, -300, -170)
    local = node(mat, "LocalPosition", -780, 180,
                 local_origin=ue.LocalPositionOrigin.INSTANCE_PRE_SKINNING)
    flex = node(mat, "ScalarParameter", -780, 320, parameter_name="ClawFlex", default_value=0.0)
    bend = custom(mat, "Counter-rotate the tips around their embedded bases", """
        float Z = max(0, Rest.z - 131);
        float A = Bend * (Right - Left);
        return float3(0, -sin(A) * Z, (cos(A) - 1) * Z);
        """, [("Rest", local, ""), ("Bend", flex, ""), ("Right", color, "G"), ("Left", color, "B")], f3, -390, 240)
    # Rotate the local displacement into world space.
    world = node(mat, "Transform", -120, 330,
                 transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                 transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    wire(bend, "", world, "")
    output(shade, "", MP.MP_BASE_COLOR)
    output(basis, "RGB", MP.MP_NORMAL)
    output(node(mat, "Constant", -270, -40, r=.37), "", MP.MP_ROUGHNESS)
    # Python has no name for this output; the project's editor library has the join.
    require(ue.NomadicDeployEditorLibrary.connect_world_position_offset(world, ""), "vertex offset output")
    MEL.recompile_material(mat)
    return mat


def glass(parent, rest):
    instance = create(GLASS, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, parent)
    # The setters return False even when they worked, so read the values back.
    MEL.set_material_instance_static_switch_parameter_value(instance, "Skinned", False)
    require(not MEL.get_material_instance_static_switch_parameter_value(instance, "Skinned"), "glass static frame")
    for key, value in (("HeadCentre", rest["centre_cm"]), ("HeadRadii", rest["radii_cm"])):
        MEL.set_material_instance_vector_parameter_value(instance, key, ue.LinearColor(*value, 1))
        back = MEL.get_material_instance_vector_parameter_value(instance, key)
        require(all(abs(a - b) < .01 for a, b in zip((back.r, back.g, back.b), value)), key)
    MEL.update_material_instance(instance)
    return instance


def tell():
    mat = create(TELL, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    color = node(mat, "VertexColor", -250, 0)
    output(color, "", MP.MP_EMISSIVE_COLOR)
    output(color, "A", MP.MP_OPACITY)
    MEL.recompile_material(mat)
    return mat


def import_atlas(path):
    task = ue.AssetImportTask()
    for key, value in dict(filename=str(path), destination_path=FOLDER, destination_name=ATLAS,
                           automated=True, replace_existing=False, save=False).items():
        task.set_editor_property(key, value)
    TOOLS.import_asset_tasks([task])
    atlas = require(ue.load_asset(FOLDER + "/" + ATLAS), "thread atlas import")
    atlas.set_editor_property("srgb", False)
    atlas.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_MASKS)
    return atlas


def baked(texture):
    mat = create(BAKED, ue.Material, ue.MaterialFactoryNew())
    color = node(mat, "VertexColor", -780, 0)
    mask = node(mat, "TextureSample", -780, -240, texture=texture,
                sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
    glow = node(mat, "ScalarParameter", -780, 200, parameter_name="ThreadGlow", default_value=.03)
    thread = node(mat, "VectorParameter", -780, 320, parameter_name="ThreadColor",
                  default_value=ue.LinearColor(.150, .0065, .013, 1))
    f3 = ue.CustomMaterialOutputType.CMOT_FLOAT3
    shine = custom(mat, "Baked interior, pane-masked", "return TextureRed * Pane * Red.rgb;",
                   [("TextureRed", mask, "R"), ("Pane", color, "A"), ("Red", thread, "")], f3, -415, 10)
    tint = custom(mat, "Vertex-baked flesh, ivory and pane tint", "return Pigment.rgb + .86 * Internal;",
                  [("Pigment", color, ""), ("Internal", shine, "")], f3, -170, -130)
    emissive = custom(mat, "Optional meal pulse inside the panes", "return Internal * Glow;",
                      [("Internal", shine, ""), ("Glow", glow, "")], f3, -170, 140)
    output(tint, "", MP.MP_BASE_COLOR)
    output(emissive, "", MP.MP_EMISSIVE_COLOR)
    output(node(mat, "Constant", -230, -260, r=.37), "", MP.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    return mat


def source_winding_needs_flip():
    # Probe the same mirror and outward source order as the unit importer.
    check = ue.DynamicMesh()
    data = ue.GeometryScriptSimpleMeshBuffers()
    data.vertices = [ue.Vector(*p) for p in ((0, 0, 0), (1, 0, 0), (0, -1, 0), (0, 0, 1))]
    data.triangles = [ue.IntVector(*t) for t in ((0, 2, 1), (0, 1, 3), (0, 3, 2), (1, 2, 3))]
    ue.GeometryScript_MeshEdits.append_buffers_to_mesh(check, data, 0)
    numbers = [x for x in ue.GeometryScript_MeshQueries.get_mesh_volume_area(check) if isinstance(x, float)]
    return numbers[1] < 0


def dynamic(level, flip):
    mesh = ue.DynamicMesh()
    for section, slot in enumerate(sorted(set(level["s"]))):
        triangles = [t for t, s in zip(level["t"], level["s"]) if s == slot]
        indices = {}
        for t in triangles:
            for v in t:
                indices.setdefault(v, len(indices))
        data = ue.GeometryScriptSimpleMeshBuffers()
        data.vertices = [ue.Vector(*level["p"][v]) for v in indices]
        data.normals = [ue.Vector(*level["n"][v]) for v in indices]
        data.uv0 = [ue.Vector2D(*level["uv"][v]) for v in indices]
        data.vertex_colors = [ue.LinearColor(*level["c"][v]) for v in indices]
        data.triangles = [ue.IntVector(indices[a], indices[c if flip else b], indices[b if flip else c])
                          for a, b, c in triangles]
        ue.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, data, section)
    require(mesh.get_triangle_count() == len(level["t"]), "dynamic buffer triangle count")
    return mesh


def static_mesh(levels, manifest, materials):
    options = ue.GeometryScriptCreateNewStaticMeshAssetOptions()
    options.enable_recompute_normals, options.enable_recompute_tangents = False, True
    options.enable_nanite, options.enable_collision = False, False
    flip = source_winding_needs_flip()
    models = [dynamic(level, flip) for level in levels]
    mesh, result = ue.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(
        models[0], FOLDER + "/" + MESH, options)
    ok = ue.GeometryScriptOutcomePins.SUCCESS
    require(mesh and result == ok, "static mesh creation")
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    reduction = ue.EditorScriptingMeshReductionOptions()
    reduction.auto_compute_lod_screen_size = False
    reduction.reduction_settings = [ue.EditorScriptingMeshReductionSettings(1., s) for s in manifest["screen_sizes"]]
    require(editor.set_lods_with_notification(mesh, reduction, False) == len(levels), "LOD source models")
    write = ue.GeometryScriptCopyMeshToAssetOptions()
    write.enable_recompute_normals, write.enable_recompute_tangents = False, True
    write.replace_materials, write.emit_transaction = False, False
    # Geometry Script writes dense section IDs per LOD. Bind each to its asset slot below.
    mesh.set_editor_property("static_materials", [ue.StaticMaterial(mat, name)
                             for mat, name in zip(materials, manifest["sections"])])
    for index, model in enumerate(models):
        lod = ue.GeometryScriptMeshWriteLOD()
        lod.lod_index = index
        _, result = ue.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(model, mesh, write, lod, True)
        require(result == ok, f"LOD {index} write")
    for spec in manifest["import_lods"]:
        lod = spec["lod"]
        require(mesh.get_num_sections(lod) == spec["sections"], f"LOD {lod} section count")
        for section, slot in enumerate(spec["material_slots"]):
            editor.set_lod_material_slot(mesh, slot, lod, section)
    editor.remove_collisions(mesh)  # rebuilds the render data, so the screen sizes come after it
    require(editor.set_lod_screen_sizes(mesh, list(manifest["screen_sizes"])), "LOD screen sizes")
    screens = editor.get_lod_screen_sizes(mesh)
    require(len(screens) == len(models) and all(abs(a - b) < 1e-5 for a, b in zip(screens, manifest["screen_sizes"])),
            f"built LOD screen sizes {screens}")
    counts = [mesh.get_num_triangles(i) for i in range(len(models))]
    require(counts == [len(q["t"]) for q in levels], f"built triangles {counts}")
    require([str(m.material_slot_name) for m in mesh.static_materials] == manifest["sections"], "material slots")
    for spec in manifest["import_lods"]:
        lod = spec["lod"]
        require(mesh.get_num_sections(lod) == spec["sections"], f"built LOD {lod} sections")
        require([editor.get_lod_material_slot(mesh, lod, s) for s in range(spec["sections"])]
                == list(spec["material_slots"]), f"built LOD {lod} material indices")
    ue.log(f"PDMERGE_GRAFT_IMPORT lod_triangles={counts} sections={[q['sections'] for q in manifest['import_lods']]}")
    return mesh


def label(assets):
    factory = ue.DataAssetFactory()
    factory.set_editor_property("data_asset_class", ue.PrimaryAssetLabel)
    asset = create(LABEL, ue.PrimaryAssetLabel, factory)
    asset.set_editor_property("explicit_assets", assets)
    rules = asset.get_editor_property("rules")
    rules.set_editor_property("cook_rule", ue.PrimaryAssetCookRule.ALWAYS_COOK)
    rules.set_editor_property("apply_recursively", True)
    asset.set_editor_property("rules", rules)
    return asset


def main():
    require(not any(EAL.does_asset_exist(FOLDER + "/" + n) for n in NAMES),
            "an output exists; this script only creates new packages")
    parent = require(ue.load_asset(SPECIMEN), SPECIMEN)
    normal = require(ue.load_asset(NORMAL), NORMAL)
    sounds = [asset for n in SOUNDS if (asset := ue.load_asset(GROWTH + "/Sounds/" + n)) is not None]
    with TemporaryDirectory(prefix="graft_atlas_", dir=WORK) as tmp:
        path = Path(tmp) / (ATLAS + ".png")
        manifest, levels = build(path)
        atlas = import_atlas(path)
    materials = (skin(normal), glass(parent, manifest["glass_rest"]), baked(atlas))
    tell_asset = tell()
    mesh = static_mesh(levels, manifest, materials)
    owned = [*materials, atlas, tell_asset, mesh]
    cook = label([*owned, parent, normal, *sounds])
    for asset in (*owned, cook):
        require(asset.get_path_name().startswith(FOLDER + "/"), "outside the graft folder")
        require(EAL.save_loaded_asset(asset, only_if_is_dirty=False), "save " + asset.get_path_name())


if __name__ == "__main__":
    main()
