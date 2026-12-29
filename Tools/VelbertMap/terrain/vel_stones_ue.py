"""Commandlet: imports the stones (vel_stones_blender.py) and builds M_VEL_Stone with its two instances.   bash run_cmdlet.sh $PWD/vel_stones_ue.py stones render"""
import glob
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Docs/Landscape")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ls_graph as G  # noqa: E402
from ls_graph import C, N, S, V  # noqa: E402
import vel_ground_material as M  # noqa: E402

MESHES = M.FOLDER + "/Meshes"
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
EAL = unreal.EditorAssetLibrary
CODE = """
float lum = dot(DD.rgb, float3(0.3, 0.6, 0.1));
float tone = lerp(0.62, 1.45, VC.r) * lerp(0.85, 1.15, RND);
float3 col = lerp(lum.xxx, DD.rgb, 0.9) * TINT.rgb * tone * lerp(float3(0.92, 0.98, 1.08), float3(1.10, 1.0, 0.86), frac(VC.r * 7.3 + RND * 3.1));
// earth and lichen at the foot, dust on top faces
float foot = saturate(VC.g * 1.5 + (MM.b - 0.5) * 0.9 - 0.25);
col = lerp(col, EARTH.rgb * lerp(0.6, 1.4, MM.b), foot);
float up = saturate((WN.z - 0.75) * 4.0) * saturate(1.3 - MM.b) * 0.35;
col = lerp(col, EARTH.rgb * 1.5, up);
col *= lerp(0.55, 1.1, smoothstep(0.1, 0.7, MM.b));
ORoughness = lerp(saturate(MM.a), 0.95, max(foot, up));
ONormal = normalize(float3((MM.rg * 2.0 - 1.0) * STRENGTH * (1.0 - 0.5 * foot), 1.0));
return col;
"""


def stone_material():
    mat = M.material("M_VEL_Stone")
    for usage in (unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES,):
        G.mel.set_material_usage(mat, usage)
    G.begin(mat, "VelStone", "Velbert Stones")
    node = G.custom(CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3, "Velbert stone", ["DD", "MM", "VC", "RND", "WN", "TINT", "EARTH", "STRENGTH"], 0, 0)
    outs = []
    for name, kind in (("ORoughness", "FLOAT1"), ("ONormal", "FLOAT3")):
        out = unreal.CustomOutput()
        out.set_editor_property("output_name", name)
        out.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, "CMOT_" + kind))
        outs.append(out)
    node.set_editor_property("additional_outputs", outs)
    for i, suffix in enumerate("DM"):
        tex = unreal.load_asset(M.TEX + "/T_VEL_Rock_" + suffix)
        e = N("TextureSampleParameter2D", -500, 300 * i, parameter_name="Rock_" + suffix, texture=tex, sampler_type=M.B_sampler(tex))
        C(e, "RGBA" if suffix == "M" else "", node, suffix * 2)
    C(N("VertexColor", -500, 600), "", node, "VC")
    C(N("PerInstanceRandom", -500, 700), "", node, "RND")
    C(N("VertexNormalWS", -500, 800), "", node, "WN")
    C(V("Tint", unreal.LinearColor(1, 1, 1, 1), -500, 900), "", node, "TINT")
    C(V("Earth", unreal.LinearColor(0.062, 0.047, 0.033, 1), -500, 1050), "", node, "EARTH")
    C(S("NormalStrength", 1.0, -500, 1200), "", node, "STRENGTH")
    P = unreal.MaterialProperty
    for out, prop in (("return", P.MP_BASE_COLOR), ("ORoughness", P.MP_ROUGHNESS), ("ONormal", P.MP_NORMAL)):
        if not G.mel.connect_material_property(node, out, prop):
            G.failures.append("root " + out)
    G.mel.recompile_material(mat)
    M.save(mat)
    st = G.mel.get_statistics(mat)
    M.say("M_VEL_Stone: ps %d, samplers %d" % (st.num_pixel_shader_instructions, st.num_samplers))


def mesh(fbx, mats):
    name = os.path.basename(fbx)[:-4]
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    d = ui.get_editor_property("static_mesh_import_data")
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, build_nanite=False, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        d.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    for k, v in dict(filename=fbx, destination_path=MESHES, destination_name=name, automated=True, save=False, replace_existing=True, options=ui).items():
        t.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    m = unreal.load_asset(MESHES + "/" + name)
    if not isinstance(m, unreal.StaticMesh):
        G.failures.append("import " + name)
        return
    big = name[7:12] in ("Block", "Stone")
    o, r = unreal.StaticMeshReductionOptions(), []
    o.auto_compute_lod_screen_size = False
    for share, screen in ((1.0, 1.0), (0.45, 0.16), (0.18, 0.07)):
        s = unreal.StaticMeshReductionSettings()
        s.percent_triangles, s.screen_size = share, screen
        r.append(s)
    o.reduction_settings = r
    SMS.set_lods(m, o)
    for i, s in enumerate(m.static_materials):
        slot = str(s.get_editor_property("material_slot_name"))
        m.set_material(i, mats["Slate" if "Slate" in slot else "Gravel"])
    SMS.remove_collisions(m)
    if "Block" in name:                                   # these stop tanks and soldiers
        SMS.add_simple_collisions(m, unreal.ScriptCollisionShapeType.NDOP18)
    M.save(m)
    b = m.get_bounding_box()
    M.say("%s tris %s box %s %s" % (name, [m.get_num_triangles(i) for i in range(m.get_num_lods())], [round(v) for v in (b.min.x, b.min.y, b.min.z)], [round(v) for v in (b.max.x, b.max.y, b.max.z)]))


def main():
    layers = list(M.LAYERS)
    M.LAYERS[:] = [("VelRock", 2.0, (1, 1, 1), 1, 0, (0, 0, 0))]
    M.import_textures()
    M.LAYERS[:] = layers
    stone_material()
    mats = {"Gravel": M.instance("MI_VEL_StoneRoad", M.FOLDER + "/M_VEL_Stone", {}, {"Tint": (1.0, 0.98, 0.94, 1)}), "Slate": M.instance("MI_VEL_StoneHill", M.FOLDER + "/M_VEL_Stone", {}, {"Tint": (0.72, 0.76, 0.84, 1)})}
    for fbx in sorted(glob.glob("V:/RR_Velbert/terrain/fbx/SM_VEL_*.fbx")):
        mesh(fbx.replace("\\", "/"), mats)
    M.say("stones done, failures %s" % G.failures)


main()
