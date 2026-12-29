# Copyright (C) Bas Blokzijl - All rights reserved.
"""Run once in a clean NullRHI commandlet. See README.md. Never rebuild a loaded target in place."""
import json
import sys
import traceback
from pathlib import Path

import unreal as u

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "BerlinMap/atmosphere")]
import atmosphere_build as ab
import move_recipe as art
from move_check import check_budget, check_system

LIB = u.EditorAssetLibrary
MEL = u.MaterialEditingLibrary
MP = u.MaterialProperty
FADE = 16.0
BASE = (1.0, 1.0, 1.0, 1.0)
SETTINGS = {
	"blend_mode": u.BlendMode.BLEND_TRANSLUCENT, "shading_model": u.MaterialShadingModel.MSM_UNLIT,
	"translucency_lighting_mode": u.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL,
	"translucency_pass": u.MaterialTranslucencyPass.MTP_BEFORE_DOF, "two_sided": True, "used_with_niagara_sprites": True,
}
COLOR_INPUTS = ["K", "Tint", "Own", "Exposure"]
COLOR = """
float3 hue = 1.0 + 0.30 * clamp(Own, -1.0, 1.0);
hue /= dot(hue, float3(0.2126, 0.7152, 0.0722));
return K * Tint * hue * Exposure;
"""
INPUTS = ["Mask", "Red", "Life", "Density", "Delta", "AtlasUV"]
ERODE = """
float2 cell = frac(AtlasUV * 8.0) - 0.5;
float edge = smoothstep(0.0, 0.085, 0.5 - max(abs(cell.x), abs(cell.y)));
float core = 1.0 - smoothstep(0.015, 0.18, dot(cell, cell));
float fold = smoothstep(0.029, 0.104, Red);
float wear = smoothstep(0.40, 0.97, Life) * (0.28 + 0.58 * core);
float coverage = edge * max(0.0, Mask * (0.06 + 0.94 * fold) - wear);
return 1.0 - exp(-coverage * Density * max(0.0, 1.0 + Delta));
"""


def require(ok, message):
	if not ok:
		raise RuntimeError("MOVE_SMOKE " + message)


def export(asset):
	path = art.SAVED / (asset.get_name() + ".t3d")
	task = u.AssetExportTask()
	task.object, task.exporter, task.filename = asset, u.ObjectExporterT3D(), str(path)
	task.automated, task.prompt, task.replace_identical = True, False, True
	require(u.Exporter.run_asset_export_task(task), f"cannot export {path}")
	return path.read_text(encoding="utf-8-sig")


def inputs(material, node):
	return list(MEL.get_inputs_for_material_expression(material, node))


def check_node(material, node, pins, code, output):
	require(isinstance(node, u.MaterialExpressionCustom), "expected custom node " + pins[0])
	names = [str(item.get_editor_property("input_name")) for item in node.get_editor_property("inputs")]
	links = inputs(material, node)
	require(names == pins and len(links) == len(pins), f"wrong inputs {names}, expected {pins}")
	require(node.get_editor_property("code").strip().splitlines() == code.strip().splitlines(), "wrong shader " + pins[0])
	require(node.get_editor_property("output_type") == output, "wrong output type " + pins[0])
	return links


def check_vector(node, name, rgba):
	require(isinstance(node, u.MaterialExpressionVectorParameter), "missing " + name)
	require(str(node.get_editor_property("parameter_name")) == name, "wrong parameter " + name)
	value = node.get_editor_property("default_value")
	require(all(abs(a - b) < 1e-6 for a, b in zip((value.r, value.g, value.b, value.a), rgba)), f"wrong {name} {value}")


def check_material(material):
	for key, value in SETTINGS.items():
		require(material.get_editor_property(key) == value, f"{key} expected {value}")
	shade = MEL.get_material_property_input_node(material, MP.MP_EMISSIVE_COLOR)
	base, color, data, exposure = check_node(material, shade, COLOR_INPUTS, COLOR, u.CustomMaterialOutputType.CMOT_FLOAT3)
	check_vector(base, "DustColour", BASE)
	check_vector(data, "DustColourOfFall", (0, 0, 0, 0))
	require(data.get_editor_property("use_custom_primitive_data") and data.get_editor_property("primitive_data_index") == 0,
			"expected primitive data 0-3")
	require(isinstance(color, u.MaterialExpressionParticleColor), "missing ParticleColor")
	require(isinstance(exposure, u.MaterialExpressionEyeAdaptationInverse), "missing inverse exposure")
	fade = MEL.get_material_property_input_node(material, MP.MP_OPACITY)
	require(isinstance(fade, u.MaterialExpressionDepthFade) and fade.get_editor_property("fade_distance_default") == FADE,
			f"expected {FADE} cm depth fade")
	links = check_node(material, inputs(material, fade)[0], INPUTS, ERODE, u.CustomMaterialOutputType.CMOT_FLOAT1)
	puff = links[0]
	require(isinstance(puff, u.MaterialExpressionParticleSubUV) and puff.get_editor_property("texture") == u.load_asset(art.FLIPBOOK),
			"expected " + art.FLIPBOOK)
	require(puff.get_editor_property("blend") and puff.get_editor_property("sampler_type") == u.MaterialSamplerType.SAMPLERTYPE_COLOR,
			"expected blended sRGB SubUV")
	require(isinstance(links[2], u.MaterialExpressionParticleRelativeTime), "missing particle age")
	require(isinstance(links[5], u.MaterialExpressionTextureCoordinate) and links[5].get_editor_property("coordinate_index") == 0,
			"missing atlas UV0")
	require(links == [puff, puff, links[2], color, data, links[5]], "wrong opacity wiring")
	text = export(material)
	require("UseConstant=True" not in "\n".join(line for line in text.splitlines() if "Expression=" in line),
			"constant overrides a material connection")
	for pin, channel in (("Mask", "A"), ("Red", "R"), ("Density", "A"), ("Delta", "A"), ("Own", "RGB"), ("Tint", "RGB")):
		pieces = [line for line in text.splitlines() if 'InputName="' + pin + '"' in line and "Inputs(" in line]
		require(len(pieces) == 1, f"missing or duplicate connection {pin}")
		for piece in pieces:
			mask = "".join(name for name in "RGBA" if "Mask" + name + "=1" in piece)
			require(mask == channel, f"{pin} expected {channel} channel, got {piece[:200]}")


def material_asset():
	if LIB.does_asset_exist(art.MATERIAL):
		check_material(u.load_asset(art.MATERIAL))
		return
	texture = u.load_asset(art.FLIPBOOK)
	require(texture and texture.get_editor_property("srgb"), "missing sRGB track flipbook " + art.FLIPBOOK)
	material = ab.TOOLS.create_asset("M_MoveStartSmoke", art.HOME, u.Material, u.MaterialFactoryNew())
	require(material is not None, "failed to create " + art.MATERIAL)
	for key, value in SETTINGS.items():
		material.set_editor_property(key, value)
	base = ab.node(material, "VectorParameter", -1450, 0, parameter_name="DustColour", default_value=u.LinearColor(*BASE))
	data = ab.node(material, "VectorParameter", -1450, 250, parameter_name="DustColourOfFall", default_value=u.LinearColor(0, 0, 0, 0),
				   use_custom_primitive_data=True, primitive_data_index=0)
	color = ab.node(material, "ParticleColor", -1450, 500)
	# UE supplies white light and full compensation on the unconnected inputs.
	exposure = ab.node(material, "EyeAdaptationInverse", -1450, 640)
	puff = ab.node(material, "ParticleSubUV", -1450, 780, texture=texture, blend=True, sampler_type=u.MaterialSamplerType.SAMPLERTYPE_COLOR)
	age = ab.node(material, "ParticleRelativeTime", -1450, 1160)
	uv = ab.node(material, "TextureCoordinate", -1450, 1370, coordinate_index=0)
	shade = ab.custom(material, -850, 150, COLOR, COLOR_INPUTS, u.CustomMaterialOutputType.CMOT_FLOAT3, "Exposure compensated smoke")
	for pin, node, channel in zip(COLOR_INPUTS, (base, color, data, exposure), ("", "RGB", "", "")):
		ab.link(node, channel, shade, pin)
	opacity = ab.custom(material, -850, 830, ERODE, INPUTS, u.CustomMaterialOutputType.CMOT_FLOAT1, "Track dust erosion")
	for pin, node, channel in zip(INPUTS, (puff, puff, age, color, data, uv), ("A", "R", "", "A", "A", "")):
		ab.link(node, channel, opacity, pin)
	fade = ab.node(material, "DepthFade", -350, 830, fade_distance_default=FADE)
	if not MEL.connect_material_expressions(opacity, "", fade, "Opacity"):
		ab.link(opacity, "", fade, "InOpacity")
	require(MEL.connect_material_property(shade, "", MP.MP_EMISSIVE_COLOR), "cannot wire unlit colour")
	require(MEL.connect_material_property(fade, "", MP.MP_OPACITY), "cannot wire opacity")
	MEL.recompile_material(material)
	check_material(material)
	require(LIB.save_loaded_asset(material, False), "failed to save " + art.MATERIAL)


def finish(entry):
	system = u.load_asset(entry["target"])
	require(isinstance(system, u.NiagaraSystem), "missing system " + entry["target"])
	box = u.Box()
	box.import_text(art.BOUNDS)
	for key, value in (("WarmupTime", 0.0), ("bDeterminism", False), ("bFixedBounds", True), ("FixedBounds", box)):
		system.set_editor_property(key, value)
	system.set_editor_property("MaxPoolSize", entry["max_pool_size"])
	system.set_editor_property("PoolPrimeSize", entry["pool_prime_size"])
	errors = check_system(entry, export(system))
	prime = system.get_editor_property("PoolPrimeSize")
	if prime != entry["pool_prime_size"]:
		errors.append(f"{entry['target']} PoolPrimeSize expected {entry['pool_prime_size']}, got {prime}")
	actual = system.get_editor_property("MaxPoolSize")
	if actual != entry["max_pool_size"]:
		errors.append(f"{entry['target']} MaxPoolSize expected {entry['max_pool_size']}, got {actual}")
	if not errors:
		require(LIB.save_loaded_asset(system, False), "save failed " + entry["target"])
		u.log(f"MOVE_SMOKE verified {entry['target']} MaxPoolSize={actual} PoolPrimeSize={prime}")
	return errors


def build():
	art.SAVED.mkdir(parents=True, exist_ok=True)
	recipe = art.recipe()
	issues = [error for entry in recipe["systems"] for error in check_budget(entry)]
	require(not issues, "\n".join(issues))
	for entry in recipe["systems"]:
		path = entry["target"]
		require(path.startswith(art.HOME + "/NS_MoveStartSmoke"), "unexpected target " + path)
		file = art.PROJECT / "Content" / (path.removeprefix("/Game/") + ".uasset")
		require(not file.exists() and not LIB.does_asset_exist(path), "refusing to overwrite " + path)
	material_asset()
	path = art.SAVED / "recipe.json"
	path.write_text(json.dumps(recipe, indent=2), encoding="utf-8")
	u.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + path.as_posix())
	errors = []
	for entry in recipe["systems"]:
		try:
			errors.extend(finish(entry))
		except Exception:
			errors.append(entry["target"] + "\n" + traceback.format_exc())
	for message in errors:
		u.log_error("MOVE_SMOKE " + message)
	require(not errors, f"{len(errors)} errors. Discard failed new assets before retrying.")
	for name in ("NS_Track_Smokes", "NS_ExhaustTank"):
		u.SystemLibrary.execute_console_command(None, "RTS.FieldKit.RadixFuelExhaust.Dump " + art.HOME.rsplit("/", 1)[0] + "/" + name)
	u.log("MOVE_SMOKE BUILD OK")


build()
