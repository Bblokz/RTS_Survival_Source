"""Builds M_RTS_Landscape_Paris (commandlet with -AllowCommandletRendering, never with a map loaded):
    bash run_cmdlet_render.sh <this file> ground_material

Berlin's landscape graph (Source/Docs/Landscape/ls_berlin_build.py, read only) with two changes the instance cannot make:
1. Berlin's film mix lays rubble grain, rubble normals and loose stones over every layer but the setts. Here tar, dried mud and
   dust keep their own surface (inputs OWN* = weights of tar, mud, dust).
2. The slag layer (BerlinGlass) shows old asphalt the mud layer dried silt and
   the cobble layer the setts of the avenue meshes (paris_ground_textures.py).
"""
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Docs/Landscape")
import ls_berlin_build as B  # noqa: E402
import ls_berlin_film as F  # noqa: E402
import ls_graph as G  # noqa: E402

FOLDER = "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain"
TEX = FOLDER + "/Textures"
SOURCE = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/texsrc/"
SWAP = {"BerlinGlass": "Asphalt", "BerlinMud": "DryMud", "BerlinCobble": "Setts"}
LUMA = {"BerlinGlass": (6.0, 0.054), "BerlinMud": (7.0, 0.080), "BerlinCobble": (8.0, 0.129)}         # height contrast, median luma of the new textures


def swap(code, old, new):
    if code.count(old) != 1:
        raise RuntimeError("Berlin's film code changed near: " + old)
    return code.replace(old, new)


CODE = swap(F.CODE, "float3 col = BC * lerp(1.0, grain, 0.45);",
            "float3 OWN = float3(OWNT, OWNM, OWNA);\nfloat own = saturate(max(OWN.x, OWN.y) + 0.55 * OWN.z);\nfloat3 col = BC * lerp(1.0, grain, 0.45 * (1.0 - 0.9 * own));")
CODE = swap(CODE, "float3 n = float3(TN.xy * 0.75 + NO.xy * 0.25, 1.0);",
            "float3 n = float3(lerp(TN.xy * 0.75 + NO.xy * 0.25, NO.xy, own), 1.0);")
CODE = swap(CODE, "BrickCover, 1.3) * BrickAmount;", "BrickCover, 1.3) * BrickAmount * (1.0 - 0.9 * saturate(OWN.x + OWN.y));")
CODE = swap(CODE, "* Debris * lerp(1.0, 0.35, cob);",
            "* Debris * lerp(1.0, 0.35, cob) * (1.0 - 0.75 * OWN.x) * (1.0 - 0.92 * OWN.y) * (1.0 - 0.4 * OWN.z);")
CODE = swap(CODE, "* Relief * lerp(1.0, 0.45, cob);", "* Relief * lerp(1.0, 0.45, cob) * (1.0 - 0.6 * OWN.x);")


def import_textures():
    """Only new or changed pictures: an unchanged texture may be held by an editor that has the map open."""
    tasks, done = [], set()
    for name in SWAP.values():
        for suffix in "DN":
            asset = "D:/UE5Projects/RTS_Survival/Content/" + TEX[6:] + "/T_Paris_%s_%s.uasset" % (name, suffix)
            if os.path.exists(asset) and os.path.getmtime(asset) > os.path.getmtime("%sT_Paris_%s_%s.png" % (SOURCE, name, suffix)):
                done.add(name + suffix)
                continue
            task = unreal.AssetImportTask()
            for key, value in dict(filename="%sT_Paris_%s_%s.png" % (SOURCE, name, suffix), destination_path=TEX,
                                   destination_name="T_Paris_%s_%s" % (name, suffix), automated=True, replace_existing=True, save=False).items():
                task.set_editor_property(key, value)
            tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name in SWAP.values():
        for suffix in "DN":
            if name + suffix in done:
                continue
            tex = unreal.load_asset("%s/T_Paris_%s_%s" % (TEX, name, suffix))
            C = unreal.TextureCompressionSettings
            tex.set_editor_property("srgb", suffix == "D")
            tex.set_editor_property("compression_settings", C.TC_BC7 if suffix == "D" else C.TC_NORMALMAP)
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD if suffix == "D" else unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
            if not unreal.EditorAssetLibrary.save_loaded_asset(tex, False):
                G.failures.append("texture not saved " + name + suffix)


_texture, _cobble_blend = B.texture, B.cobble_blend
_own = {}


def texture(layer, suffix):
    return unreal.load_asset("%s/T_Paris_%s_%s" % (TEX, SWAP[layer], suffix)) if layer in SWAP else _texture(layer, suffix)


def cobble_blend(makes_heights, x, y):
    """Also the weights of tar, mud and dust: the same height blend over 1 / 0 (one blend each: a colour blend arrives as a scalar)."""
    for k, own in enumerate(("BerlinGlass", "BerlinMud", "BerlinAsh")):
        _own[k] = B.layer_blend([(G.const(1.0 if name == own else 0.0, x - 160, y + 900 * (k + 1) + 60 * i), height)
                                 for i, ((name, *_), (_, height)) in enumerate(zip(B.LAYERS, makes_heights))], x, y + 900 * (k + 1))
    return _cobble_blend(makes_heights, x, y)


def film_mix(cobble_weight, color_var, function, x, y):
    parts = G.N("BreakMaterialAttributes", x, y)
    G.C(color_var, "Result", parts, "Attr")
    custom, code = G.custom, F.CODE

    def with_own(text, output_type, description, names, cx, cy):
        return custom(CODE, output_type, "Paris film mix", names + ["OWNT", "OWNM", "OWNA"], cx, cy) if text is code else \
            custom(text, output_type, description, names, cx, cy)
    G.custom = with_own
    try:
        node = F.film([(parts, "BaseColor"), (parts, "Roughness"), (parts, "Normal")], (cobble_weight, ""), x=x + 400, y=y)
    finally:
        G.custom = custom
    for k, pin in enumerate(("OWNT", "OWNM", "OWNA")):
        G.C(_own[k], "", node, pin)
    make = G.N("MakeMaterialAttributes", x + 700, y)
    for pin, out in (("BaseColor", "return"), ("Roughness", "ORoughness"), ("Normal", "ONormal"), ("Specular", "OSpecular")):
        G.C(node, out, make, pin)
    G.C(parts, "AmbientOcclusion", make, "AmbientOcclusion")
    return make


def run():
    G.failures.clear()
    import_textures()
    B.BERLIN_DIR, B.MAT_NAME, B.MAT_PATH = FOLDER, "M_RTS_Landscape_Paris", FOLDER + "/M_RTS_Landscape_Paris"
    B.DESC = "LSParis"
    B.LAYERS = [(n, p, o, *LUMA.get(n, (c, m)), rgb) for n, p, o, c, m, rgb in B.LAYERS]
    B.texture, B.cobble_blend, B.film_mix = texture, cobble_blend, film_mix
    B.film_switch = lambda on, on_out, off, off_out, x, y: on           # the film mix is always on here
    material = B.material_asset()
    B.build(material)
    G.mel.recompile_material(material)
    B.save(material)
    st = G.mel.get_statistics(material)
    unreal.log_warning("PARIS_ ground material: ps %d, samplers %d, texture samples %s, failures %s, fallbacks %s" % (
        st.num_pixel_shader_instructions, st.num_samplers, st.num_pixel_texture_samples, G.failures, B.fallbacks))


run()
