"""Builds M_WAR_Landscape (commandlet with -AllowCommandletRendering, never with a map loaded):
    bash run_cmdlet_render.sh <this file> ground_material

Berlin's landscape graph (Source/Docs/Landscape/ls_berlin_build.py, read only) with two changes the instance cannot make:
1. Berlin's film mix lays rubble grain, rubble normals and loose stones over every layer but the setts. Here tar, dried mud and
   dust keep their own surface (inputs OWN* = weights of tar, mud, dust).
2. The slag layer (BerlinGlass) shows old asphalt, the mud layer dried silt and
   the cobble layer the setts of the avenue meshes (warsaw_ground_textures.py).
3. The river bed: Berlin mixes a five times larger sample of every layer in by noise, which made mud plates as large as a tank. Here
   that sample is three times larger and only shows in a few old pools. Smooth silt, lighter and darker areas of 20 to 60 m and a wet
   shore by world height (full at -335, gone at -300 plus or minus 12) come on top. Wet = colour x 0.45, roughness 0.46, as the crust of the package River.
"""
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Docs/Landscape")
import ls_berlin_build as B  # noqa: E402
import ls_berlin_film as F  # noqa: E402
import ls_graph as G  # noqa: E402

FOLDER = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Terrain"
TEX = FOLDER + "/Textures"
MASTER = "M_WAR_Landscape_B"            # editors that have the map open hold its files: save a new version under the other name (.._A/_B) and switch the instance
SOURCE = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/terrain/texsrc/"
SWAP = {"BerlinGlass": "Asphalt", "BerlinMud": "RiverSilt", "BerlinCobble": "SettsArc", "BerlinAsh": "Sand"}
LUMA = {"BerlinGlass": (6.0, 0.054), "BerlinMud": (7.0, 0.080), "BerlinCobble": (8.0, 0.129), "BerlinAsh": (5.0, 0.22)}         # height contrast, median luma of the new textures


def swap(code, old, new):
    if code.count(old) != 1:
        raise RuntimeError("Berlin's film code changed near: " + old)
    return code.replace(old, new)


CODE = swap(F.CODE, "float3 col = BC * lerp(1.0, grain, 0.45);",
            "float3 OWN = float3(OWNT, OWNM, OWNA);\nfloat own = saturate(max(OWN.x, OWN.y) + 0.55 * OWN.z);\nfloat3 col = BC * lerp(1.0, grain, 0.45 * (1.0 - 0.9 * own));")
CODE = swap(CODE, "float bl = max(dot(BC, lw), 0.01);", """
float wetb = 1.0 - smoothstep(-335.0, -300.0, WP.z + clamp((M1.a - 0.5) * 87.0, -14.0, 14.0) + (RL.b - 0.5) * 8.0);
float silt = max(COVER(M1.g * 0.6 + M2.g * 0.4, 0.42, 1.2), wetb) * OWNM;       // smooth ground hides the plates, and with them the tile
float area = clamp((M2.r - 0.5) / 0.16, -1.5, 1.5) * 0.65 + clamp((M1.r - 0.5) / 0.16, -1.5, 1.5) * 0.35;
BC = lerp(BC, float3(0.094, 0.086, 0.077), silt * 0.85);
BC *= 1.0 + 0.26 * area * OWNM;
BC = lerp(BC, BC * float3(1.16, 1.05, 0.86), saturate(area) * OWNM);            // light areas are sandier, dark ones greyer
NO.xy *= 1.0 - 0.85 * silt;
float bl = max(dot(BC, lw), 0.01);""")
CODE = swap(CODE, "OSpecular = lerp(lerp(0.5, 0.15, damp), 0.25, gloss);", """col *= lerp(1.0, 0.45, wetb);
rough = lerp(rough, 0.46, wetb);
n = lerp(n, float3(0, 0, 1), 0.6 * wetb);
OSpecular = lerp(lerp(lerp(0.5, 0.15, damp), 0.25, gloss), 0.3, wetb);""")
CODE = swap(CODE, "float3 n = float3(TN.xy * 0.75 + NO.xy * 0.25, 1.0);",
            "float3 n = float3(lerp(TN.xy * 0.75 + NO.xy * 0.25, NO.xy, own), 1.0);")
# Three grounds, told apart by height and place: grey brick dust in the upper city, dark damp soil along the river road, brown earth with cinders in Praga.
# Setts, tar, silt and sand keep their colour. The river bed (below -60) is untouched.
CODE = swap(CODE, "float3 n = float3(lerp(TN.xy", """float loose_ground = 1.0 - own;
float upper = smoothstep(500.0, 1100.0, WP.z + (M1.g - 0.5) * 500.0);
float dry = smoothstep(-70.0, -15.0, WP.z);
float praga = smoothstep(-400.0, 400.0, WP.y - 2500.0 + 0.216 * WP.x) * dry * (1.0 - upper);
float road = dry * (1.0 - upper) * (1.0 - praga);
float gl = dot(col, lw);
col = lerp(col, lerp(gl.xxx, col, 0.50) * float3(1.00, 0.975, 0.95), upper * loose_ground);
col = lerp(col, lerp(gl.xxx, col, 0.62) * float3(0.72, 0.72, 0.72), road * loose_ground);
col = lerp(col, lerp(gl.xxx, col, 0.80) * float3(0.93, 0.87, 0.80) * lerp(1.0, 0.62, smoothstep(0.50, 0.62, M1.a * 0.6 + M2.b * 0.4)), praga * loose_ground);
float start = smoothstep(6900.0, 4600.0, length(WP.xy - float2(9500.0, 30500.0)) + (M1.g - 0.5) * 2600.0);      // the old square under the base: cinders and brown dirt on every layer
gl = dot(col, lw);
col = lerp(col, lerp(gl.xxx, col, 0.90) * float3(0.86, 0.80, 0.72) * lerp(1.0, 0.70, smoothstep(0.46, 0.62, M1.a * 0.5 + M2.b * 0.5)), start);
float3 n = float3(lerp(TN.xy""")
CODE = swap(CODE, "BrickCover, 1.3) * BrickAmount;", "BrickCover, 1.3) * BrickAmount * (1.0 - 0.9 * saturate(OWN.x + OWN.y));")
CODE = swap(CODE, "* Debris * lerp(1.0, 0.35, cob);",
            "* Debris * lerp(1.0, 0.35, cob) * (1.0 - 0.75 * OWN.x) * (1.0 - 0.92 * OWN.y) * (1.0 - 0.4 * OWN.z);")
CODE = swap(CODE, "* Relief * lerp(1.0, 0.45, cob);", "* Relief * lerp(1.0, 0.45, cob) * (1.0 - 0.6 * OWN.x);")


def import_textures():
    """Only new or changed pictures: an unchanged texture may be held by an editor that has the map open."""
    tasks, done = [], set()
    for name in SWAP.values():
        for suffix in "DN":
            asset = "D:/UE5Projects/RTS_Survival/Content/" + TEX[6:] + "/T_WAR_%s_%s.uasset" % (name, suffix)
            if os.path.exists(asset) and os.path.getmtime(asset) > os.path.getmtime("%sT_WAR_%s_%s.png" % (SOURCE, name, suffix)):
                done.add(name + suffix)
                continue
            task = unreal.AssetImportTask()
            for key, value in dict(filename="%sT_WAR_%s_%s.png" % (SOURCE, name, suffix), destination_path=TEX,
                                   destination_name="T_WAR_%s_%s" % (name, suffix), automated=True, replace_existing=True, save=False).items():
                task.set_editor_property(key, value)
            tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name in SWAP.values():
        for suffix in "DN":
            if name + suffix in done:
                continue
            tex = unreal.load_asset("%s/T_WAR_%s_%s" % (TEX, name, suffix))
            C = unreal.TextureCompressionSettings
            tex.set_editor_property("srgb", suffix == "D")
            tex.set_editor_property("compression_settings", C.TC_BC7 if suffix == "D" else C.TC_NORMALMAP)
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD if suffix == "D" else unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
            if not unreal.EditorAssetLibrary.save_loaded_asset(tex, False):
                G.failures.append("texture not saved " + name + suffix)


_texture, _cobble_blend, _build_layer = B.texture, B.cobble_blend, B.build_layer
_own = {}


def texture(layer, suffix):
    return unreal.load_asset("%s/T_WAR_%s_%s" % (TEX, SWAP[layer], suffix)) if layer in SWAP else _texture(layer, suffix)


def build_layer(index, layer, shared, x, y):
    if layer[0] != "BerlinMud":
        return _build_layer(index, layer, shared, x, y)
    uv_m, macro_alpha, jitter, _ = shared
    pools = G.custom("return smoothstep(0.47, 0.52, A);", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                     "old pools (A runs from 0.2 to 0.6)", ["A"], x + 700, y + 160)
    G.C(macro_alpha, "", pools, "A")
    return _build_layer(index, layer, (uv_m, pools, jitter, G.const(1.0 / 3.0, x + 160, y + 180)), x, y)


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
        return custom(CODE, output_type, "Warsaw film mix", names + ["OWNT", "OWNM", "OWNA", "WP"], cx, cy) if text is code else \
            custom(text, output_type, description, names, cx, cy)
    G.custom = with_own
    try:
        node = F.film([(parts, "BaseColor"), (parts, "Roughness"), (parts, "Normal")], (cobble_weight, ""), x=x + 400, y=y)
    finally:
        G.custom = custom
    for k, pin in enumerate(("OWNT", "OWNM", "OWNA")):
        G.C(_own[k], "", node, pin)
    G.C(G.N("WorldPosition", x + 100, y - 200), "", node, "WP")
    make = G.N("MakeMaterialAttributes", x + 700, y)
    for pin, out in (("BaseColor", "return"), ("Roughness", "ORoughness"), ("Normal", "ONormal"), ("Specular", "OSpecular")):
        G.C(node, out, make, pin)
    G.C(parts, "AmbientOcclusion", make, "AmbientOcclusion")
    return make


def run():
    G.failures.clear()
    import_textures()
    B.BERLIN_DIR, B.MAT_NAME, B.MAT_PATH = FOLDER, MASTER, FOLDER + "/" + MASTER
    B.DESC = "LSWarsaw"
    B.LAYERS = [(n, p, o, *LUMA.get(n, (c, m)), rgb) for n, p, o, c, m, rgb in B.LAYERS]
    B.texture, B.cobble_blend, B.film_mix, B.build_layer = texture, cobble_blend, film_mix, build_layer
    B.film_switch = lambda on, on_out, off, off_out, x, y: on           # the film mix is always on here
    material = B.material_asset()
    B.build(material)
    G.mel.recompile_material(material)
    B.save(material)
    if not G.failures:
        mi = unreal.load_asset(FOLDER + "/MI_WAR_Landscape")
        G.mel.set_material_instance_parent(mi, material)
        for key, value in (("BerlinMud_TileSize", 8.0), ("BerlinMud_Wetness", 0.0)):
            G.mel.set_material_instance_scalar_parameter_value(mi, key, value)
        G.mel.update_material_instance(mi)
        if not unreal.EditorAssetLibrary.save_loaded_asset(mi, False):
            G.failures.append("instance not saved")
    st = G.mel.get_statistics(material)
    unreal.log_warning("WARSAW_ ground material: ps %d, samplers %d, texture samples %s, failures %s, fallbacks %s" % (
        st.num_pixel_shader_instructions, st.num_samplers, st.num_pixel_texture_samples, G.failures, B.fallbacks))


if os.environ.get("WARSAW_MATERIAL") == "textures":          # new pictures only; the graph stays as it is
    G.failures.clear()
    import_textures()
    unreal.log_warning("WARSAW_ ground textures imported, failures %s" % G.failures)
else:
    run()
