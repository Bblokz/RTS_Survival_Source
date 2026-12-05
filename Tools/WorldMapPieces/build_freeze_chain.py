"""Builds the map assets of the freeze relay chain (headless, -nullrhi).

  1. M_WorldFrostCorridor: the frozen ground drawn along a road. Lit, masked, no emission: white hoar in world-space
     noise, dense along the middle of the band and broken up toward its edges, so the band reads as frozen ground
     with a ragged rim and not as a painted stripe.
  2. The relay piece "Cold Mortar" and its wreck, imported from
     Saved/WorldMapUIDesigns/FreezeRelay/model (SM_WorldRelay_ColdMortar.glb, SM_WorldRelay_ColdMortar_Wreck.glb)
     with the same pipeline as the mission landmarks. Skipped with a log line while the model files are missing.
Everything goes to /Game/RTS_Survival/WorldCampaign/MapObjects/Enemy/FreezeRelay, where UWorldFreezeChainSettings
looks for it. WORLDFROST_REBUILD=1 deletes and rebuilds the frost material.
Log: Saved/WorldMapPieces/build_freeze_chain.txt
"""
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import piece_lib as lib  # noqa: E402
import concrete_lib  # noqa: E402
os.environ["WORLDPIECES_IMPORT_ONLY"] = "1"
import build_pieces  # noqa: E402  (helpers only)

FOLDER = "/Game/RTS_Survival/WorldCampaign/MapObjects/Enemy/FreezeRelay"
FROST_NAME = "M_WorldFrostCorridor"
MODEL_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                         "WorldMapUIDesigns", "FreezeRelay", "model")
MESHES = ("SM_WorldRelay_ColdMortar", "SM_WorldRelay_ColdMortar_Wreck")
CODE = "Relay"
# Noise features per world unit: frost patches of about a piece width, with finer breakup on top.
PATCH_NOISE_SCALE = 0.006
GRAIN_NOISE_SCALE = 0.05

library = unreal.MaterialEditingLibrary


def node(material, expression_class, x, y, **properties):
    expression = library.create_material_expression(material, expression_class, x, y)
    for name, value in properties.items():
        expression.set_editor_property(name, value)
    return expression


def link(source, target, target_input, source_output=""):
    if not library.connect_material_expressions(source, source_output, target, target_input):
        lib.log("LINK FAILED %s -> %s.%s" % (source.get_name(), target.get_name(), target_input))


def binary(material, expression_class, a, b, x, y):
    """a and b are nodes or numbers; a number becomes the node's constant."""
    expression = node(material, expression_class, x, y)
    for value, pin, constant in ((a, "A", "const_a"), (b, "B", "const_b")):
        if isinstance(value, (int, float)):
            expression.set_editor_property(constant, float(value))
        else:
            link(value, expression, pin)
    return expression


def unary(material, expression_class, source, x, y):
    expression = node(material, expression_class, x, y)
    link(source, expression, "")
    return expression


def build_frost_material():
    path = FOLDER + "/" + FROST_NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        if os.environ.get("WORLDFROST_REBUILD", "") != "1":
            lib.log("frost material exists, kept")
            return unreal.load_asset(path)
        lib.log("delete old frost material: %s" % unreal.EditorAssetLibrary.delete_asset(path))
    material = lib.asset_tools.create_asset(FROST_NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    multiply, add, subtract = (unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd,
                               unreal.MaterialExpressionSubtract)
    saturate, one_minus = unreal.MaterialExpressionSaturate, unreal.MaterialExpressionOneMinus

    # Without a Position input the noise node uses the world position times its scale: no stretch along the band.
    patches = node(material, unreal.MaterialExpressionNoise, -1500, 0, scale=PATCH_NOISE_SCALE, levels=3,
                   output_min=0.0, output_max=1.0)
    grain = node(material, unreal.MaterialExpressionNoise, -1500, 250, scale=GRAIN_NOISE_SCALE, levels=2,
                 output_min=0.0, output_max=1.0)

    # 0 on the middle line of the band, 1 on both edges (texture V of the engine plane runs across the spline).
    coordinate = node(material, unreal.MaterialExpressionTextureCoordinate, -1500, 500)
    across_v = node(material, unreal.MaterialExpressionComponentMask, -1300, 500, r=False, g=True, b=False, a=False)
    link(coordinate, across_v, "")
    across = unary(material, unreal.MaterialExpressionAbs,
                   binary(material, subtract, binary(material, multiply, across_v, 2.0, -1100, 500), 1.0, -900, 500),
                   -700, 500)

    # Coverage: full in the middle, thinning to nothing at the edge; the noise decides where it breaks first.
    density = node(material, unreal.MaterialExpressionScalarParameter, -1100, 800, parameter_name="FrostDensity",
                   default_value=1.15)
    coverage = binary(material, subtract, density, across, -700, 800)
    breakup = binary(material, add, binary(material, multiply, patches, 0.7, -1100, 0),
                     binary(material, multiply, grain, 0.3, -1100, 250), -900, 100)
    # Frost where coverage beats the noise: a soft-edged, patchy band.
    mask = unary(material, saturate, binary(material, multiply, binary(material, subtract, coverage, breakup, -500, 400),
                                           8.0, -300, 400), -100, 400)
    library.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK)

    # Hoar white under the map's warm light needs a cold base colour, or it reads as pale sand. No emission.
    thick = node(material, unreal.MaterialExpressionVectorParameter, -700, -400, parameter_name="FrostColor",
                 default_value=unreal.LinearColor(0.62, 0.76, 0.95, 1.0))
    thin = node(material, unreal.MaterialExpressionVectorParameter, -700, -200, parameter_name="ThinFrostColor",
                default_value=unreal.LinearColor(0.38, 0.48, 0.62, 1.0))
    thickness = unary(material, saturate, binary(material, multiply, binary(material, subtract, coverage, breakup,
                                                                          -500, -300), 2.5, -300, -300), -100, -300)
    colour = node(material, unreal.MaterialExpressionLinearInterpolate, 100, -300)
    link(thin, colour, "A")
    link(thick, colour, "B")
    link(thickness, colour, "Alpha")
    grained = binary(material, multiply, colour, binary(material, add, binary(material, multiply, grain, 0.25, 100, 0),
                                                        0.85, 300, 0), 500, -200)
    library.connect_material_property(grained, "", unreal.MaterialProperty.MP_BASE_COLOR)
    roughness = node(material, unreal.MaterialExpressionConstant, 500, 200, r=0.75)
    library.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    specular = node(material, unreal.MaterialExpressionConstant, 500, 350, r=0.3)
    library.connect_material_property(specular, "", unreal.MaterialProperty.MP_SPECULAR)

    lib.log("frost spline mesh usage: %s" % (library.set_material_usage(
        material, unreal.MaterialUsage.MATUSAGE_SPLINE_MESH),))
    library.recompile_material(material)
    lib.save(material)
    lib.log("frost material %s: %d nodes" % (FROST_NAME, library.get_num_material_expressions(material)))
    return material


def import_relay(masters, mesh_name):
    glb_path = os.path.join(MODEL_DIR, mesh_name + ".glb")
    if not os.path.exists(glb_path):
        lib.log("NO MODEL YET " + glb_path)
        return
    prefix, texture_prefix = "M_WL_%s_" % CODE, "T_WL_%s_" % CODE
    slot_materials, keep_paths = build_pieces.glb_slot_materials(
        masters, glb_path, os.path.join(MODEL_DIR, "textures"), FOLDER, prefix, texture_prefix)
    concrete = None
    for slot_name in list(slot_materials):
        short = slot_name[len(prefix):] if slot_name.startswith(prefix) else slot_name
        if "Concrete" in short:
            if concrete is None:
                concrete = concrete_lib.concrete_instance(
                    masters["concrete"], FOLDER, "MI_WL_%s_CastConcrete" % CODE, **build_pieces.CONCRETE_LOOK)
                keep_paths.add(FOLDER + "/MI_WL_%s_CastConcrete" % CODE)
            slot_materials[slot_name] = concrete
    mesh, created = lib.import_mesh(glb_path, FOLDER, mesh_name)
    if mesh is None:
        lib.log("IMPORT FAILED " + glb_path)
        return
    lib.finish_mesh(mesh, slot_materials, created, keep_paths)
    unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).remove_collisions(mesh)
    lib.save(mesh)
    bounds = mesh.get_bounding_box()
    lib.log("imported %s: size %.0f x %.0f x %.0f, slots %s" % (
        mesh_name, bounds.max.x - bounds.min.x, bounds.max.y - bounds.min.y, bounds.max.z - bounds.min.z,
        [str(slot.material_slot_name) for slot in mesh.static_materials]))


def main():
    build_frost_material()
    masters = lib.ensure_master_materials(lib.OUT_DIR)
    masters["concrete"] = concrete_lib.ensure_concrete_material()
    for mesh_name in MESHES:
        try:
            import_relay(masters, mesh_name)
        except Exception:
            lib.log(traceback.format_exc())


lib.LINES.clear()
try:
    main()
except Exception:
    lib.log(traceback.format_exc())
lib.write_log("build_freeze_chain.txt")
