"""Import the Greenhouse vegetation pack and build its shared Unreal material."""

import json
import sys
from pathlib import Path

import unreal


ROOT = Path(unreal.Paths.project_dir()).resolve()
ART = ROOT / "_AssetSource" / "GreenhouseVegetation"
OUTPUT = ROOT / "Saved" / "GreenhouseUnreal"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Vegetation"
ASSETS = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MAT = unreal.MaterialEditingLibrary


def save(asset):
    if not ASSETS.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Save failed: {asset.get_path_name()}")


def import_file(filename, folder, options=None, name=None):
    task = unreal.AssetImportTask()
    task.filename = str(filename)
    task.destination_name = name or filename.stem
    task.destination_path = f"{HOME}/{folder}"
    task.automated = True
    task.replace_existing = False
    task.save = False
    if options:
        task.options = options
    TOOLS.import_asset_tasks([task])
    return task.get_objects()


def texture(name, normal=False):
    path = f"{HOME}/Textures/{name}"
    asset = unreal.load_asset(path) if ASSETS.does_asset_exist(path) else None
    if asset is None:
        asset, = [a for a in import_file(ART / (name + ".png"), "Textures") if isinstance(a, unreal.Texture2D)]
    asset.set_editor_property("srgb", not normal)
    asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if normal
                              else unreal.TextureCompressionSettings.TC_BC7)
    asset.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if normal
                              else unreal.TextureGroup.TEXTUREGROUP_WORLD)
    save(asset)
    return asset


def make_material(base, normal, rebuild=False):
    name = "M_Greenhouse_Vegetation"
    path = f"{HOME}/Materials/{name}"
    material = unreal.load_asset(path) if ASSETS.does_asset_exist(path) else None
    if material is None:
        material = TOOLS.create_asset(name, path.rsplit("/", 1)[0], unreal.Material, unreal.MaterialFactoryNew())
    if MAT.get_num_material_expressions(material):
        if not rebuild:
            return material
        MAT.delete_all_material_expressions(material)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    material.set_editor_property("used_with_skeletal_mesh", True)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)

    def node(cls, x, y, **properties):
        result = MAT.create_material_expression(material, cls, x, y)
        if result is None:
            raise RuntimeError(f"Cannot create {cls}")
        for key, value in properties.items():
            result.set_editor_property(key, value)
        return result

    def link(source, out, target, inlet):
        if not MAT.connect_material_expressions(source, out, target, inlet):
            raise RuntimeError(f"Connection failed: {source.get_name()}.{out} -> {target.get_name()}.{inlet}")

    def output(source, out, slot):
        if not MAT.connect_material_property(source, out, slot):
            raise RuntimeError(f"Material output failed: {slot}")

    def scalar(name, value, x, y):
        return node(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)

    def custom(code, inputs, x, y, description, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
        expression = node(unreal.MaterialExpressionCustom, x, y, code=code, description=description,
                          output_type=output_type)
        slots = []
        for name, _, _ in inputs:
            slot = unreal.CustomInput()
            slot.set_editor_property("input_name", name)
            slots.append(slot)
        expression.set_editor_property("inputs", slots)
        for name, source, out in inputs:
            link(source, out, expression, name)
        return expression

    color = node(unreal.MaterialExpressionTextureSampleParameter2D, -1160, -180,
                 parameter_name="Atlas_Albedo_Emission", texture=base,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    nmap = node(unreal.MaterialExpressionTextureSampleParameter2D, -1160, 100,
                parameter_name="Atlas_Normal", texture=normal,
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    vertex = node(unreal.MaterialExpressionVertexColor, -1250, 420)
    details = custom("return normalize(float3(N.xy * Strength, max(0.01, N.z)));",
                     [("N", nmap, "RGB"), ("Strength", scalar("NormalStrength", 1.0, -1100, 285), "")],
                     -650, 100, "Shared bark and leaf tangent-space normal")
    output(details, "", unreal.MaterialProperty.MP_NORMAL)
    output(color, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    float1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    mineral = custom(
        """float deposit = smoothstep(0.35, 0.80, Mask);
        float ore = smoothstep(0.028, 0.14, Color.g - max(Color.r, Color.b) * 0.74);
        float seam = 0.29 * smoothstep(0.58, 0.89, Mask);
        return saturate(max(deposit * ore, seam));""",
        [("Mask", color, "A"), ("Color", color, "RGB")], -835, -30,
        "Ore flecks and mineralized bark seams", float1)
    metallic = custom(
        "return saturate(Ore * Amount);",
        [("Ore", mineral, ""), ("Amount", scalar("MineralMetallic", 0.68, -820, -155), "")],
        -540, -25, "Metallic inclusions only", float1)
    roughness = custom(
        """float facet = smoothstep(0.08, 0.40, dot(Color, float3(0.2126, 0.7152, 0.0722)));
        float polish = clamp(OreRoughness + (1.0 - facet) * 0.14, 0.12, 0.85);
        return lerp(OuterRoughness, polish, Ore);""",
        [("Ore", mineral, ""), ("Color", color, "RGB"),
         ("OuterRoughness", scalar("BarkLeafRoughness", 0.70, -780, 22), ""),
         ("OreRoughness", scalar("MineralRoughness", 0.19, -780, 92), "")],
        -450, 160, "Rough bark and waxy leaf to polished crystal", float1)
    output(metallic, "", unreal.MaterialProperty.MP_METALLIC)
    output(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    emission = custom(
        "float mask=saturate((Mask-0.035)*1.037); return float3(0.085,1,0.035)*(pow(mask,1.65)*Glow);",
        [("Mask", color, "A"), ("Glow", scalar("RadixiteGlow", 6.4, -1050, -400), "")],
        -650, -390, "Local Radixite seams and crystal emission")
    output(emission, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    motion = custom(
        """
        // The unpainted (white) plant meshes, including skeletal plants, should stay out of WPO.
        float enabled = 1.0 - step(0.9, G);
        float t = (DebugClock >= 0.0 ? DebugClock : T) * Speed;
        float phase = frac(dot(Position.xy, float2(0.00029, 0.00041))) * 6.2831853 + B * 3.0;
        float sway = sin(t + phase) + 0.30 * sin(t * 2.3 + phase * 1.7);
        float lift = 0.13 * sin(t * 1.4 + phase);
        return float3(sway, sway * 0.43, lift) * (R * R * Strength * enabled);
        """,
        [("R", vertex, "R"), ("G", vertex, "G"), ("B", vertex, "B"),
         ("Position", node(unreal.MaterialExpressionObjectPositionWS, -1100, 670), ""),
         ("T", node(unreal.MaterialExpressionTime, -1100, 810), ""),
         ("Speed", scalar("WindSpeed", 1.8, -1100, 925), ""),
         ("Strength", scalar("WindStrengthCm", 36.0, -1100, 1030), ""),
         ("DebugClock", scalar("WindClockOverride", -1.0, -1100, 1135), "")],
        -630, 490, "Tree wind: pinned R mask and B phase, compatible with the project's foliage vertex colors")
    if not unreal.NomadicDeployEditorLibrary.connect_world_position_offset(motion, ""):
        raise RuntimeError("Cannot connect World Position Offset")
    MAT.layout_material_expressions(material)
    MAT.recompile_material(material)
    save(material)
    return material


def mesh_options(skeletal):
    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_materials = False
    options.import_textures = False
    options.automated_import_should_detect_type = False
    options.import_as_skeletal = skeletal
    options.import_animations = False
    options.import_rigid_mesh = False
    options.create_physics_asset = False
    options.mesh_type_to_import = (unreal.FBXImportType.FBXIT_SKELETAL_MESH if skeletal else
                                   unreal.FBXImportType.FBXIT_STATIC_MESH)
    if skeletal:
        data = options.skeletal_mesh_import_data
    else:
        data = options.static_mesh_import_data
        data.auto_generate_collision = False
        data.combine_meshes = True
        data.build_nanite = False
        data.generate_lightmap_u_vs = False
    data.convert_scene_unit = True
    data.vertex_color_import_option = unreal.VertexColorImportOption.REPLACE
    data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    return options


def set_material(mesh, material):
    if isinstance(mesh, unreal.StaticMesh):
        if mesh.get_num_sections(0) != 1:
            raise RuntimeError(f"Expected one static mesh section: {mesh.get_name()}")
        mesh.set_material(0, material)
    else:
        slots = mesh.get_editor_property("materials")
        if len(slots) != 1:
            raise RuntimeError(f"Expected one skeletal mesh material slot: {mesh.get_name()}")
        slots[0].material_interface = material
        mesh.set_editor_property("materials", slots)
    save(mesh)


def import_mesh(filename, meta, material):
    skeletal = filename.stem.startswith("SK_")
    root = f"{HOME}/Meshes"
    path = f"{root}/{filename.stem}"
    mesh = unreal.load_asset(path) if ASSETS.does_asset_exist(path) else None
    if skeletal and mesh and not mesh.get_editor_property("skeleton"):
        # A previous interrupted import saved this new mesh without its generated skeleton.
        if not ASSETS.delete_asset(path):
            raise RuntimeError(f"Cannot replace the incomplete first-pass import {path}")
        mesh = None
    if not mesh:
        import_file(filename, "Meshes", mesh_options(skeletal))
        mesh = unreal.load_asset(path)
    if mesh is None:
        raise RuntimeError(f"Missing imported mesh: {filename}")
    set_material(mesh, material)
    bounds = mesh.get_bounds().box_extent
    expected = max(meta["dimensions_m"]) * 100
    imported = max(bounds.x, bounds.y, bounds.z) * 2
    if not 0.72 <= imported / expected <= 1.35:
        raise RuntimeError(f"FBX scale mismatch for {mesh.get_name()}: {imported:g} cm vs {expected:g} cm")
    result = {"mesh": mesh.get_path_name(), "size_cm": round(imported, 2), "material": material.get_path_name()}
    if skeletal:
        skeleton = mesh.get_editor_property("skeleton")
        save(skeleton)
        anim_name = meta["animation"]["action"]
        anim_folder = f"{HOME}/Animations"
        anim_path = f"{anim_folder}/{anim_name}"
        clip = unreal.load_asset(anim_path) if ASSETS.does_asset_exist(anim_path) else None
        if not clip:
            options = mesh_options(True)
            options.import_mesh = False
            options.import_animations = True
            options.original_import_type = unreal.FBXImportType.FBXIT_SKELETAL_MESH
            options.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
            options.skeleton = skeleton
            options.anim_sequence_import_data.set_editor_property(
                "animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
            clips = [asset for asset in import_file(filename, "Animations", options, name=anim_name)
                     if isinstance(asset, unreal.AnimSequence)]
            clip = clips[0] if len(clips) == 1 else unreal.load_asset(anim_path)
        if not clip:
            raise RuntimeError(f"Missing imported animation at {anim_path}")
        save(clip)
        if not 1.90 <= clip.get_play_length() <= 2.10:
            raise RuntimeError(f"Unexpected clip length {clip.get_play_length()} for {mesh.get_name()}")
        result["animation"] = clip.get_path_name()
        result["clip_seconds"] = clip.get_play_length()
    return result


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    # Isolated commandlet/editor owns these new packages; flush any dirty packages before bulk work.
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(False, True)
    if "surface-only" in sys.argv[1:]:
        base = unreal.load_asset(f"{HOME}/Textures/T_Greenhouse_Vegetation_D")
        normal = unreal.load_asset(f"{HOME}/Textures/T_Greenhouse_Vegetation_N")
        if not base or not normal:
            raise RuntimeError("Run the Greenhouse asset import before refreshing the shared surface")
        material = make_material(base, normal, rebuild=True)
        unreal.log(f"GREENHOUSE SURFACE PASS: {material.get_path_name()} "
                   f"{unreal.NomadicDeployEditorLibrary.describe_world_position_offset(material)}")
        return
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    base = texture("T_Greenhouse_Vegetation_D")
    normal = texture("T_Greenhouse_Vegetation_N", normal=True)
    material = make_material(base, normal)
    source = {}
    for metadata in ("Build_Report.json", "Tree_Build_Report.json"):
        source.update(json.loads((ART / metadata).read_text(encoding="utf-8")))
    result = {name: import_mesh(ART / meta["fbx"], meta, material) for name, meta in source.items()}
    assert len(result) == 20 and sum("animation" in row for row in result.values()) == 4
    report = {"material": material.get_path_name(), "textures": [base.get_path_name(), normal.get_path_name()],
              "wind": unreal.NomadicDeployEditorLibrary.describe_world_position_offset(material), "meshes": result}
    (OUTPUT / "Import_Report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    unreal.log("GREENHOUSE IMPORT PASS: 20 meshes, four animations, one material and one atlas layout")


main()
