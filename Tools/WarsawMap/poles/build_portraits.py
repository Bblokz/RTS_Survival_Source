"""Talking portraits of the Poles: textures, an instance of the Mosin head-nod UI material per face, the Slate brushes. W_BP_Portrait
gets them from after_restart.sh.
    run_headless.sh build_portraits.py portraits dev          pictures from WarsawPoles/Renders (zawada_portrait.py)
"""
import json
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/poles")
from patient_save import finish, save  # noqa: E402

RENDERS = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawPoles/Renders/"
FOLDER = "/Game/RTS_Survival/Textures/GameUI/WarsawPortraits"
MASTER = "/Game/RTS_Survival/Textures/GameUI/MosinPortrait/M_UI_MosinHeadNod"
SIZE_BRUSH = "/Game/RTS_Survival/Textures/GameUI/Announcer/SB_Portrait_AnnouncerScope"
REF_TEX = "/Game/RTS_Survival/Textures/GameUI/Commanders/Portraits/T_Commander_Balanced"
WHO = {"Zawada": 0.0, "Fighter": 37.0}                    # start of the nod, so the two never move together
ASPECT = 1024 / 1350
EAL, MEL, TOOLS = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
FAIL = []


def log(*a):
    unreal.log("POLES " + " ".join(str(x) for x in a))


def fail(*a):
    FAIL.append(a); log("FAILED", *a)


def texture(who, tail):
    name = "T_Portrait_Pole%s%s" % (who, tail)
    t = unreal.AssetImportTask()
    for k, v in dict(filename="%s%s/%s%s.png" % (RENDERS, who, who, tail), destination_path=FOLDER, destination_name=name, replace_existing=True, automated=True, save=False,
                     factory=unreal.TextureFactory()).items():
        t.set_editor_property(k, v)
    TOOLS.import_asset_tasks([t])
    a, ref = unreal.load_asset(FOLDER + "/" + name), unreal.load_asset(REF_TEX)
    for p in ("lod_group", "mip_gen_settings", "compression_settings", "srgb", "never_stream", "lod_bias"):
        a.set_editor_property(p, ref.get_editor_property(p))
    if tail:
        a.set_editor_property("srgb", False); a.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    save(FOLDER + "/" + name)
    log("texture", name, a.blueprint_get_size_x(), a.blueprint_get_size_y())
    return a


def make(name, cls, factory):
    path = FOLDER + "/" + name
    return unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, FOLDER, cls, factory)


def portrait(who, offset):
    pic, mask, at = texture(who, ""), texture(who, "_Mask"), json.load(open("%s%s/%s_anchors.json" % (RENDERS, who, who)))
    log("anchors", who, json.dumps(at)[:600])
    mi = make("MI_UI_Pole%sHeadNod" % who, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(MASTER))
    for k, v in (("Portrait", pic), ("HeadMask", mask)):
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
        if MEL.get_material_instance_texture_parameter_value(mi, k) != v:
            fail("texture", who, k)
    vec = {"Neck": (at["neck"][0] * ASPECT, at["neck"][1], 0, 0)}
    for i, e in enumerate(at["eyes"][:2]):                 # picture coordinates to units of the picture height
        c, a, b = e["c"], e["a"], e["b"]
        vec["Eye%d" % i], vec["Eye%dAxes" % i] = (c[0] * ASPECT, c[1], 0, 0), (a[0] * ASPECT, a[1], b[0] * ASPECT, b[1])
    for k, v in vec.items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
        g = MEL.get_material_instance_vector_parameter_value(mi, k)
        if max(abs(x - y) for x, y in zip((g.r, g.g, g.b, g.a), v)) > 1e-4:
            fail("vector", who, k)
    MEL.set_material_instance_scalar_parameter_value(mi, "TimeOffset", offset)
    MEL.update_material_instance(mi); save(FOLDER + "/" + mi.get_name())
    s = make("SB_Portrait_Pole" + who, unreal.SlateBrushAsset, unreal.SlateBrushAssetFactory())
    ref, b = unreal.load_asset(SIZE_BRUSH).get_editor_property("brush"), s.get_editor_property("brush")
    for k, v in (("resource_object", mi), ("image_size", ref.get_editor_property("image_size")), ("draw_as", unreal.SlateBrushDrawType.IMAGE), ("tint_color", ref.get_editor_property("tint_color"))):
        b.set_editor_property(k, v)
    s.set_editor_property("brush", b); save(FOLDER + "/" + s.get_name())
    log("brush", s.get_path_name())
    return s


try:
    for w, o in WHO.items():
        if os.path.exists("%s%s/%s_anchors.json" % (RENDERS, w, w)):
            portrait(w, o)
except Exception as e:                                     # noqa: BLE001
    import traceback
    fail(repr(e), traceback.format_exc()[-900:].replace("\n", " | "))
for path in finish():
    fail("not saved, still held by another program:", path)
log("DONE OK" if not FAIL else "DONE WITH %d FAILURES" % len(FAIL))
