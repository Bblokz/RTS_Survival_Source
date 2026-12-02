"""Builds the assets of the sniper aim laser (URTSWeaponVFXSettings::SniperAimLaser).

    M_SniperAimLaser        unlit additive, Emissive = Color * Intensity * soft core (1 - fresnel)
    SM_SniperAimLaser_Beam  copy of the engine cylinder: 100 tall along Z, 100 across, pivot in the centre
    SM_SniperAimLaser_Dot   copy of the engine sphere: 100 across, pivot in the centre

Run headless (not in the shared editor):
    UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nosplash
The folder is listed under DirectoriesToAlwaysCook (assets named only by C++ settings).
"""
import unreal

FOLDER = "/Game/RTS_Survival/ImpactSfxVfx/SniperAimLaser"
MATERIAL_NAME = "M_SniperAimLaser"
MESH_SOURCES = {
    "SM_SniperAimLaser_Beam": "/Engine/BasicShapes/Cylinder",
    "SM_SniperAimLaser_Dot": "/Engine/BasicShapes/Sphere",
}

lib = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary


def build_material():
    path = f"{FOLDER}/{MATERIAL_NAME}"
    if assets.does_asset_exist(path):
        material = assets.load_asset(path)
        print("material exists, rebuilding nodes", path)
        for _ in range(5):
            if lib.get_num_material_expressions(material) == 0:
                break
            lib.delete_all_material_expressions(material)
    else:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        material = tools.create_asset(MATERIAL_NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())

    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", False)
    # Readable through dust and smoke at the RTS camera distance; fog would wash the thin beam out.
    material.set_editor_property("use_translucency_vertex_fog", False)

    color = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -800, -200)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1.0, 0.04, 0.02, 1.0))

    intensity = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -800, 0)
    intensity.set_editor_property("parameter_name", "Intensity")
    intensity.set_editor_property("default_value", 12.0)

    # Bright core, soft edges: faces seen edge-on (the silhouette of the thin cylinder / the sphere rim) fade out.
    fresnel = lib.create_material_expression(material, unreal.MaterialExpressionFresnel, -800, 200)
    fresnel.set_editor_property("exponent", 1.5)
    fresnel.set_editor_property("base_reflect_fraction", 0.0)
    core = lib.create_material_expression(material, unreal.MaterialExpressionOneMinus, -560, 200)
    lib.connect_material_expressions(fresnel, "", core, "")
    core_soft = lib.create_material_expression(material, unreal.MaterialExpressionPower, -360, 200)
    lib.connect_material_expressions(core, "", core_soft, "Base")
    core_exp = lib.create_material_expression(material, unreal.MaterialExpressionConstant, -560, 320)
    core_exp.set_editor_property("r", 0.6)
    lib.connect_material_expressions(core_exp, "", core_soft, "Exp")

    color_times_intensity = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -360, -100)
    lib.connect_material_expressions(color, "", color_times_intensity, "A")
    lib.connect_material_expressions(intensity, "", color_times_intensity, "B")

    emissive = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -120, 0)
    lib.connect_material_expressions(color_times_intensity, "", emissive, "A")
    lib.connect_material_expressions(core_soft, "", emissive, "B")
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    lib.recompile_material(material)
    print("material saved", assets.save_loaded_asset(material, False))
    return material


def build_mesh(name, source, material):
    path = f"{FOLDER}/{name}"
    if not assets.does_asset_exist(path):
        mesh = assets.duplicate_asset(source, path)
    else:
        mesh = assets.load_asset(path)
    if mesh is None:
        unreal.log_error(f"could not create {path} from {source}")
        return
    # Nanite draws only opaque/masked materials: an additive laser on a Nanite mesh renders the default material.
    nanite = mesh.get_editor_property("nanite_settings")
    nanite.set_editor_property("enabled", False)
    mesh.set_editor_property("nanite_settings", nanite)
    mesh.set_material(0, material)
    # Drawn only; the laser component also turns collision off.
    body = mesh.get_editor_property("body_setup")
    if body is not None:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        unreal.EditorStaticMeshLibrary.remove_collisions(mesh)
    bounds = mesh.get_bounds()
    print(name, "bounds origin", bounds.origin, "extent", bounds.box_extent)
    print(name, "saved", assets.save_loaded_asset(mesh, False))


def main():
    if not assets.does_directory_exist(FOLDER):
        assets.make_directory(FOLDER)
    material = build_material()
    for name, source in MESH_SOURCES.items():
        build_mesh(name, source, material)
    print("SNIPER_AIM_LASER_ASSETS_DONE")


main()
