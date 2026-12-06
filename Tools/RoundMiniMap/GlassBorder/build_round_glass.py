"""Builds / updates the round minimap glass border + pane materials (V1..V3) and their instances.

Headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<this> -nullrhi ...
Only touches /Game/RTS_Survival/Blueprints/GameUI/MiniMap/RoundGlass/.
W_BP_MiniMap references these assets: existing assets are NEVER deleted or recreated. An existing master is updated
in place (Custom node HLSL + parameter defaults); a missing one is created. Instances get the spec values.
"""
import os
import sys
import traceback

import unreal

HERE = r"D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/GlassBorder"
sys.path.insert(0, HERE)
import importlib  # noqa: E402
import glass_graph as G  # noqa: E402
importlib.reload(G)

LOG = os.path.join(HERE, "build_out.txt")
lines = []
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary


def log(s):
    lines.append(str(s))
    open(LOG, "w", encoding="utf-8").write("\n".join(lines))


def find_custom(mat):
    mask = MEL.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    custom = MEL.get_inputs_for_material_expression(mat, mask)[0]
    if custom.get_class().get_name() != "MaterialExpressionCustom":
        raise RuntimeError("no Custom node behind emissive in " + mat.get_name())
    return custom


def update_master(mat, spec):
    custom = find_custom(mat)
    names = [str(i.get_editor_property("input_name")) for i in custom.get_editor_property("inputs")]
    want = ["UV"] + [n for n, _ in spec["scalars"]] + [n for n, _ in spec["vectors"]]
    if names != want:
        raise RuntimeError("%s inputs changed %s -> %s: needs a graph edit, not a value update"
                           % (mat.get_name(), names, want))
    custom.set_editor_property("code", spec["code"])
    values = dict(spec["scalars"])
    values.update(dict(spec["vectors"]))
    for pin_name, node in zip(names, MEL.get_inputs_for_material_expression(mat, custom)):
        if pin_name == "UV":
            continue
        if node.get_class().get_name() == "MaterialExpressionAppendVector":
            node = MEL.get_inputs_for_material_expression(mat, node)[0]
            node.set_editor_property("default_value", unreal.LinearColor(*values[pin_name]))
        else:
            node.set_editor_property("default_value", float(values[pin_name]))
    MEL.recompile_material(mat)


try:
    if not EAL.does_directory_exist(G.FOLDER):
        EAL.make_directory(G.FOLDER)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for key, spec in G.SPECS.items():
        mname = G.master_name(key)
        mpath = G.FOLDER + "/" + mname
        desc = "Round minimap glass %s (derived from %s)" % (key.replace("_", " "), spec["source"])
        if EAL.does_asset_exist(mpath):
            mat = unreal.load_asset(mpath)
            update_master(mat, spec)
            log("updated master %s" % mname)
        else:
            mat = G.create_material(G.FOLDER, mname, spec, preview=False, description=desc)
            log("created master %s" % mname)
        ipath = G.FOLDER + "/" + G.instance_name(key)
        if EAL.does_asset_exist(ipath):
            mi = unreal.load_asset(ipath)
        else:
            mi = tools.create_asset(G.instance_name(key), G.FOLDER, unreal.MaterialInstanceConstant,
                                    unreal.MaterialInstanceConstantFactoryNew())
            MEL.set_material_instance_parent(mi, mat)
        for n, v in spec["scalars"]:
            MEL.set_material_instance_scalar_parameter_value(mi, n, float(v))
        for n, v in spec["vectors"]:
            MEL.set_material_instance_vector_parameter_value(mi, n, unreal.LinearColor(*v))
        MEL.update_material_instance(mi)
        EAL.save_loaded_asset(mat, False)
        EAL.save_loaded_asset(mi, False)
        log("saved %s + %s" % (mname, G.instance_name(key)))
    log("DONE")
except Exception:
    log("FAIL\n" + traceback.format_exc())
