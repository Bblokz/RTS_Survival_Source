"""Headless (infcamo import): for each suit of the job, imports the painted texture (texture settings copied from the
stock base colour texture), duplicates the stock material and swaps its base colour (instance: the texture parameter
named in the job; plain material: every texture node that samples the stock base colour texture), then writes a test
VeterancyCamoData with the job's entries: each stock material -> the suit's camo, marked per mesh. "reuse" entries
point stock materials at camo materials that already exist (a mesh sharing another suit's UVs).

Args: --job=<json> (written by infcamo.py). Report: job["report"].
"""
import json
import sys
import traceback

import unreal

ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
JOB = json.load(open(ARGS["job"]))
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
report = {"suits": {}, "errors": [], "da_entries": []}


def import_texture(png, folder, name, like):
    task = unreal.AssetImportTask()
    task.filename = png
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    tex = unreal.load_asset(folder + "/" + name)
    for prop in ("srgb", "compression_settings", "lod_group", "mip_gen_settings", "filter"):
        try:
            tex.set_editor_property(prop, like.get_editor_property(prop))
        except Exception:
            pass
    eal.save_loaded_asset(tex)
    return tex


def texture_nodes(material):
    base = material.get_path_name()
    for kind in ("TextureSample", "TextureSampleParameter2D"):
        for index in range(300):
            node = unreal.find_object(None, "%s:MaterialExpression%s_%d" % (base, kind, index))
            if node:
                yield node


def make_camo(suit):
    like = unreal.load_asset(suit["base_texture"].split(".")[0])
    tex = import_texture(suit["png"], suit["dest"], suit["texture"], like)
    path = suit["dest"] + "/" + suit["material"]
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    camo = eal.duplicate_asset(suit["template"].split(".")[0], path)
    if isinstance(camo, unreal.MaterialInstance):
        mel.set_material_instance_texture_parameter_value(camo, suit["base_param"], tex)
        mel.update_material_instance(camo)
        check = mel.get_material_instance_texture_parameter_value(camo, suit["base_param"])
        swapped = 1 if check and check.get_path_name() == tex.get_path_name() else 0
    else:
        swapped = 0
        for node in texture_nodes(camo):
            current = node.get_editor_property("texture")
            if current and current.get_path_name() == like.get_path_name():
                node.set_editor_property("texture", tex)
                swapped += 1
        mel.recompile_material(camo)
    eal.save_loaded_asset(camo)
    report["suits"][suit["suit"]] = {"texture": tex.get_path_name(), "material": camo.get_path_name(),
                                     "swapped": swapped}
    if swapped == 0:
        report["errors"].append("%s: base colour not swapped" % suit["suit"])
    return camo


def describe(swap):
    camo = swap.get_editor_property("camo_material")
    plain = swap.get_editor_property("plain_veterancy_material")
    per_mesh = swap.get_editor_property("marked_material_per_mesh")
    return {"camo": camo.get_path_name() if camo else None, "plain": plain.get_path_name() if plain else None,
            "marked": sorted("%s=%s" % (k.get_path_name(), v.get_path_name()) for k, v in per_mesh.items())}


def swap_entry(stock, meshes, camo):
    sw = unreal.VeterancyCamoSwap()
    material = unreal.load_asset(stock.split(".")[0])
    if material is None:
        raise RuntimeError("missing stock material " + stock)
    sw.set_editor_property("camo_material", material)
    sw.set_editor_property("marked_material_per_mesh", {unreal.load_asset(m.split(".")[0]): camo for m in meshes})
    return sw


try:
    swaps = []
    for suit in JOB["suits"]:
        camo = make_camo(suit)
        for e in suit["entries"]:
            swaps.append(swap_entry(e["stock"], e["meshes"], camo))
    for e in JOB.get("reuse", []):
        swaps.append(swap_entry(e["stock"], e["meshes"], unreal.load_asset(e["camo"].split(".")[0])))
    da_path = JOB["da"]
    folder, name = da_path.rsplit("/", 1)
    if eal.does_asset_exist(da_path):
        eal.delete_asset(da_path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.VeterancyCamoData)
    da = tools.create_asset(name, folder, unreal.VeterancyCamoData, factory)
    da.set_editor_property("m_swaps", swaps)
    eal.save_loaded_asset(da)
    report["da"] = da_path
    report["da_entries"] = [describe(s) for s in unreal.load_asset(da_path).get_editor_property("m_swaps")]
except Exception:
    report["errors"].append(traceback.format_exc())
finally:
    json.dump(report, open(JOB["report"], "w"), indent=1)
    unreal.SystemLibrary.quit_editor()
