"""SK_Greenhouse room props (owner 2026-12-11: "Implement all in ue"): the 10 round 2 concept props as Unreal assets.

- Meshes: D:/Blender/.../CustomMapItems/Environment/Greenhouse/Props/export_props_ue.py (ue_out/SM_GHP_*.fbx,
  props_ue.json: cm, Unreal frame, long axis along Y, standing on z 0 round the origin). Vertex colour: R baked
  ambient occlusion, G the tint variant inside a shared slot (wood light / dark, burlap / band / canvas, ...).
- Textures: the scanned sets already in the project (ModularIndustrialPipe, WarBunker soil) plus Props/tex
  (planks, procedural terracotta and burlap weave, gen_props_textures.py) and the field kit's Fabric_D.
- Materials: one master per slot, M_GHP_<slot> (Greenhouse/Props/Materials); glass reuses the kit's translucent
  M_GH_GlassPane. Shell-hole copies: <master>_WallHolesField + MI_GHP_<slot>_HolesField (kit glass: its own).
- Groups (props_ue.json "group"):
    static  SM_GHP_SoilHopper, SM_GHP_WaterTank: heavy cover that blocks everything, placed as StaticMesh actors.
    coverM  BP_GHP_PeatSacks / PotPallets / PalletRack / SaplingCrates / HeatingPipes: AnySide breach pieces,
            medium + heavy vehicles break them, light vehicles and infantry go round, shells cut holes (as the
            kit's BP_GH_Cover_*).
    glass   BP_GHP_Trolleys / WardianCases / GardenClutter: AnyVehicle, every vehicle crushes them (as BP_GH_RoofFall_*).
  Breach settings, debris and sounds are gh_r2_build's GROUPS / DEBRIS. Health: own table Props/DT_GHP_Props
  (the kit's DT_GH_Cover is left alone).

Run in an editor with no placed prop loaded:
    import gh_props_build as GP; print(GP.run())
"""
import json
import os
import sys

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/"
for _p in (TOOLS + "SkirmishMaps", TOOLS + "BerlinMap/garden", TOOLS + "WallChunks"):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import gh_pbr                                  # noqa: E402  (Graph helper)
import gh_r2_build as R2                       # noqa: E402  (breach groups, debris, glass field)
import garden_walls_build as GW                # noqa: E402
import make_wall_field_holes_material as F     # noqa: E402

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
HOME = ENV + "Greenhouse/Props"
MATS = HOME + "/Materials"
TEXH = HOME + "/Textures"
KIT_MATS = ENV + "Greenhouse/Kit/Materials"
SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Props/"
SPEC_FILE = SRC + "props_ue.json"
DT_PATH = HOME + "/DT_GHP_Props"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/"
EDITS = OUT + "props_health_pin_edits.json"
REPORT = OUT + "props_build_report.json"

IPT = "/Game/ModularIndustrialPipe/Textures/"
SOIL = "/Game/WarBunker/Textures/T_Soil01_"
NEW_TEX = {   # asset name -> (file, kind)
    "T_GHP_Planks_D": (SRC + "tex/T_GHP_Planks_D.png", "colour"),
    "T_GHP_Planks_N": (SRC + "tex/T_GHP_Planks_N.png", "normal"),
    "T_GHP_Terracotta_D": (SRC + "tex/T_GHP_Terracotta_D.png", "colour"),
    "T_GHP_Terracotta_N": (SRC + "tex/T_GHP_Terracotta_N.png", "normal"),
    "T_GHP_Terracotta_R": (SRC + "tex/T_GHP_Terracotta_R.png", "mask"),
    "T_GHP_Weave_N": (SRC + "tex/T_GHP_Weave_N.png", "normal"),
    "T_GHP_Fabric_D": ("D:/Blender/BlenderProjects/BlenderTanks/(KADO-3D)/Variants/SovietFieldKit/src/Fabric_D.png", "colour"),
}
HEALTH = {"SM_GHP_PeatSacks": 520.0, "SM_GHP_PotPallets": 360.0, "SM_GHP_PalletRack": 600.0,
          "SM_GHP_SaplingCrates": 420.0, "SM_GHP_HeatingPipes": 560.0,
          "SM_GHP_Trolleys": 180.0, "SM_GHP_WardianCases": 140.0, "SM_GHP_GardenClutter": 120.0}
# slot -> hole look: (rebar, inner colour, inner darken)
HOLE = {"GHP_Steel": (0.0, (0.07, 0.045, 0.03), 0.6), "GHP_Metal": (0.0, (0.05, 0.05, 0.05), 0.6),
        "GHP_Rust": (0.0, (0.07, 0.045, 0.03), 0.6), "GHP_Concrete": (0.6, (0.10, 0.095, 0.09), 0.65),
        "GHP_Wood": (0.0, (0.12, 0.08, 0.05), 0.6), "GHP_Terracotta": (0.0, (0.25, 0.11, 0.06), 0.5),
        "GHP_Cloth": (0.0, (0.08, 0.06, 0.04), 0.6), "GHP_Tray": (0.0, (0.3, 0.3, 0.3), 0.4),
        "GHP_Spill": (0.0, (0.08, 0.06, 0.04), 0.6), "GHP_Water": (0.0, (0.02, 0.03, 0.02), 0.3),
        "GHP_Leaf": (0.0, (0.03, 0.06, 0.02), 0.4), "GHP_Glow": (0.0, (0.1, 0.3, 0.1), 0.2)}
GLASS_SLOT = "M_GH_Glass"


def load_spec():
    return json.load(open(SPEC_FILE))


def bp_name(mesh):
    return "BP_" + mesh[3:]


def row_name(mesh):
    return "Dest_" + mesh[3:]


# ================================================================================================== textures
def step_textures(force=False):
    log = []
    todo = [n for n in NEW_TEX if force or not EAL.does_asset_exist(TEXH + "/" + n)]
    tasks = []
    for name in todo:
        task = unreal.AssetImportTask()
        task.filename = NEW_TEX[name][0]
        task.destination_path = TEXH
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = False
        tasks.append(task)
    if tasks:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name, (_, kind) in NEW_TEX.items():
        t = unreal.load_asset(TEXH + "/" + name)
        if t is None:
            log.append(name + ": NOT IMPORTED")
            continue
        TC = unreal.TextureCompressionSettings
        if kind == "normal":
            t.set_editor_property("compression_settings", TC.TC_NORMALMAP)
            t.set_editor_property("srgb", False)
        elif kind == "mask":
            t.set_editor_property("compression_settings", TC.TC_MASKS)
            t.set_editor_property("srgb", False)
        else:
            t.set_editor_property("srgb", True)
        EAL.save_loaded_asset(t, False)
        log.append(name + " ok")
    return log


# ================================================================================================== materials
class Graph(gh_pbr.Graph):
    """gh_pbr.Graph that also gives grayscale textures (e.g. T_SteelRusted_01_roughness) a grayscale sampler."""

    def tex(self, path, uv):
        n = super().tex(path, uv)
        t = unreal.load_asset(path)
        if t.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_GRAYSCALE:
            st = unreal.MaterialSamplerType
            n.set_editor_property("sampler_type", st.SAMPLERTYPE_GRAYSCALE if t.get_editor_property("srgb")
                                  else st.SAMPLERTYPE_LINEAR_GRAYSCALE)
        return n


GRIME = """
float g = saturate((0.95 - VC.r) / 0.6) * %(amt).2f;
base = lerp(base, float3%(dark)s, g);
"""


def _grime(amt=0.75, dark="(0.03, 0.025, 0.018)"):
    return GRIME % {"amt": amt, "dark": dark}


def _const(g, v):
    n = g.node(unreal.MaterialExpressionConstant, -300)
    n.set_editor_property("r", float(v))
    return n


def m_steel(mat):
    """Bottle-green paint flaking off rust: the scanned paint-over-rust set, grey paint recoloured (Blender recipe)."""
    g = Graph(mat)
    uv = g.uv(1 / 1.6)
    c = g.tex(IPT + "T_metal_rust_3_BaseColor", uv)
    o = g.tex(IPT + "T_metal_rust_3_OcclusionRoughnessMetallic", uv)
    n = g.tex(IPT + "T_metal_rust_3_Normal", uv)
    vc = g.colour()
    mask = ("float mx = max(C.r, max(C.g, C.b)); float mn = min(C.r, min(C.g, C.b));"
            "float m = saturate((0.7 - (mx - mn) / max(mx, 1e-4)) / 0.12);")
    base = g.code(mask + "float3 base = lerp(C, mx * 1.8 * float3(0.11, 0.38, 0.19), m);" + _grime() + "return base;",
                  [("C", c, "RGB"), ("VC", vc, "")])
    rough = g.code(mask + "float gr = saturate((0.95 - VC.r) / 0.6) * 0.75; return saturate(lerp(O.g, 0.5, m) + gr * 0.25);",
                   [("C", c, "RGB"), ("O", o, "RGB"), ("VC", vc, "")], 1, -300)
    metal = g.code(mask + "return O.b * 0.45 * (1.0 - m);", [("C", c, "RGB"), ("O", o, "RGB")], 1, -300)
    ao = g.code("return lerp(0.4, 1.0, VC.r);", [("VC", vc, "")], 1, -300)
    g.done(base, rough, g.normal(n, 1.4), metal=metal, ao=ao)


def m_metal(mat):
    """G 0 dark machined steel / 0.5 green garden hose / 1 rubber."""
    g = Graph(mat)
    uv = g.uv(1.0)
    c, n, mt = g.tex(IPT + "T_metal_1_basecolor", uv), g.tex(IPT + "T_metal_1_normal", uv), g.tex(IPT + "T_metal_1_metallic", uv)
    vc = g.colour()
    w = "float hose = step(0.25, VC.g) * (1.0 - step(0.75, VC.g)); float rub = step(0.75, VC.g); float st = 1.0 - hose - rub;"
    base = g.code(w + "float3 base = C * (st * 0.35 + hose * float3(0.12, 0.25, 0.08) + rub * 0.12);" + _grime() + "return base;",
                  [("C", c, "RGB"), ("VC", vc, "")])
    rough = g.code(w + "return st * 0.45 + hose * 0.5 + rub * 0.85;", [("VC", vc, "")], 1, -300)
    metal = g.code(w + "return st * M.r;", [("VC", vc, ""), ("M", mt, "RGB")], 1, -300)
    normal = g.code(w + "float3 nn = N; nn.xy *= st * 1.2 + hose * 0.4 + rub * 0.6; return normalize(nn);",
                    [("VC", vc, ""), ("N", n, "RGB")], 3, -300)
    ao = g.code("return lerp(0.4, 1.0, VC.r);", [("VC", vc, "")], 1, -300)
    g.done(base, rough, normal, metal=metal, ao=ao)


def m_scan(base_t, normal_t, tile, rough_t=None, metal_t=None, tint=(1, 1, 1), nstr=1.0, rough_c=0.8, grime=0.7,
           rmo=False):
    def build(mat):
        g = Graph(mat)
        uv = g.uv(1.0 / tile)
        c, n = g.tex(base_t, uv), g.tex(normal_t, uv)
        vc = g.colour()
        base = g.code("float3 base = C * float3(%f, %f, %f);" % tint + _grime(grime) + "return base;",
                      [("C", c, "RGB"), ("VC", vc, "")])
        if rmo:
            r = g.tex(rough_t, uv)
            rough = g.code("return R.r;", [("R", r, "RGB")], 1, -300)
            metal = None
        else:
            rough = g.code("return R.r;", [("R", g.tex(rough_t, uv), "RGB")], 1, -300) if rough_t else _const(g, rough_c)
            metal = g.code("return M.r;", [("M", g.tex(metal_t, uv), "RGB")], 1, -300) if metal_t else None
        ao = g.code("return lerp(0.4, 1.0, VC.r);", [("VC", vc, "")], 1, -300)
        g.done(base, rough, g.normal(n, nstr), metal=metal, ao=ao)
    return build


def m_wood(mat):
    g = Graph(mat)
    uv = g.uv(1 / 1.1)
    c, n = g.tex(TEXH + "/T_GHP_Planks_D", uv), g.tex(TEXH + "/T_GHP_Planks_N", uv)
    vc = g.colour()
    base = g.code("float3 base = C * lerp(float3(0.62, 0.46, 0.31), float3(0.30, 0.22, 0.15), step(0.5, VC.g));"
                  + _grime() + "return base;", [("C", c, "RGB"), ("VC", vc, "")])
    rough = g.code("return lerp(0.85, 0.8, step(0.5, VC.g));", [("VC", vc, "")], 1, -300)
    ao = g.code("return lerp(0.4, 1.0, VC.r);", [("VC", vc, "")], 1, -300)
    g.done(base, rough, g.normal(n, 1.6), ao=ao)


def m_terracotta(mat):
    g = Graph(mat)
    uv = g.uv(2.0)
    c, n, r = (g.tex(TEXH + "/T_GHP_Terracotta_" + k, uv) for k in "DNR")
    vc = g.colour()
    base = g.code("float3 base = C;" + _grime(0.6) + "return base;", [("C", c, "RGB"), ("VC", vc, "")])
    rough = g.code("return R.r;", [("R", r, "RGB")], 1, -300)
    ao = g.code("return lerp(0.4, 1.0, VC.r);", [("VC", vc, "")], 1, -300)
    g.done(base, rough, g.normal(n, 1.0), ao=ao)


def m_cloth(mat):
    """G 0 burlap / 0.5 green sack band / 1 canvas lagging."""
    g = Graph(mat)
    c = g.tex(TEXH + "/T_GHP_Fabric_D", g.uv(1 / 0.6))
    n = g.tex(TEXH + "/T_GHP_Weave_N", g.uv(1 / 0.46))
    vc = g.colour()
    w = "float band = step(0.25, VC.g) * (1.0 - step(0.75, VC.g)); float can = step(0.75, VC.g); float bur = 1.0 - band - can;"
    base = g.code(w + "float3 base = C * (bur * float3(0.62, 0.47, 0.30) + band * float3(0.22, 0.34, 0.20) + can * float3(0.85, 0.83, 0.74)) * float3(0.85, 0.8, 0.75);"
                  + _grime(0.6) + "return base;", [("C", c, "RGB"), ("VC", vc, "")])
    rough = g.code(w + "return lerp(0.95, 0.85, can);", [("VC", vc, "")], 1, -300)
    ao = g.code("return lerp(0.4, 1.0, VC.r);", [("VC", vc, "")], 1, -300)
    g.done(base, rough, g.normal(n, 0.8), ao=ao)


def m_tray(mat):
    """G 0 white specimen-tray plastic / 1 crate stencil paint."""
    g = Graph(mat)
    vc = g.colour()
    base = g.code("float3 base = lerp(float3(0.72, 0.74, 0.72), float3(0.55, 0.52, 0.45), step(0.5, VC.g));"
                  + _grime(0.85, "(0.08, 0.06, 0.04)") + "return base;", [("VC", vc, "")])
    rough = g.code("float gr = saturate((0.95 - VC.r) / 0.6); return lerp(lerp(0.42, 0.85, gr), 0.9, step(0.5, VC.g));",
                   [("VC", vc, "")], 1, -300)
    ao = g.code("return lerp(0.4, 1.0, VC.r);", [("VC", vc, "")], 1, -300)
    g.done(base, rough, ao=ao)


def m_water(mat):
    g = Graph(mat)
    base = g.node(unreal.MaterialExpressionConstant3Vector, -300)
    base.set_editor_property("constant", unreal.LinearColor(0.012, 0.03, 0.022, 1.0))
    g.done(base, _const(g, 0.05))


def m_leaf(mat):
    """G 0 green / 0.5 red / 1 teal: two tones broken up by the soil scan, waxy."""
    g = Graph(mat)
    s = g.tex(SOIL + "D", g.uv(1 / 0.25))
    vc = g.colour()
    base = g.code("""
float t = saturate(dot(S, float3(0.33, 0.33, 0.33)) * 4.0);
float red = step(0.25, VC.g) * (1.0 - step(0.75, VC.g)); float teal = step(0.75, VC.g); float grn = 1.0 - red - teal;
float3 c1 = grn * float3(0.04, 0.12, 0.04) + red * float3(0.18, 0.04, 0.06) + teal * float3(0.04, 0.16, 0.14);
float3 c2 = grn * float3(0.12, 0.26, 0.08) + red * float3(0.30, 0.10, 0.10) + teal * float3(0.10, 0.30, 0.26);
float3 base = lerp(c1, c2, t);""" + _grime(0.5) + "return base;", [("S", s, "RGB"), ("VC", vc, "")])
    g.done(base, _const(g, 0.45))


def m_glow(mat):
    """Radixite nodules: lit green with an emissive core."""
    g = Graph(mat)
    base = g.node(unreal.MaterialExpressionConstant3Vector, -300)
    base.set_editor_property("constant", unreal.LinearColor(0.45, 1.0, 0.45, 1.0))
    em = g.node(unreal.MaterialExpressionConstant3Vector, -300)
    em.set_editor_property("constant", unreal.LinearColor(0.45 * 6, 1.0 * 6, 0.45 * 6, 1.0))
    g.prop(em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    g.done(base, _const(g, 0.2))


MASTERS = {
    "GHP_Steel": m_steel,
    "GHP_Metal": m_metal,
    "GHP_Rust": m_scan(IPT + "T_SteelRusted_01_basecolor", IPT + "T_SteelRusted_01_normal", 1.2,
                       IPT + "T_SteelRusted_01_roughness", IPT + "T_SteelRusted_01_metallic", nstr=1.6),
    "GHP_Concrete": m_scan(IPT + "T_Concrete_wall_2_basecolor", IPT + "T_Concrete_wall_2_normal", 2.5,
                           IPT + "T_Concrete_wall_2_roughness", tint=(0.95, 0.93, 0.88), nstr=1.5),
    "GHP_Wood": m_wood,
    "GHP_Terracotta": m_terracotta,
    "GHP_Cloth": m_cloth,
    "GHP_Tray": m_tray,
    "GHP_Spill": m_scan(SOIL + "D", SOIL + "N", 0.8, SOIL + "RMO", tint=(0.17, 0.11, 0.07), nstr=2.0, grime=0.5, rmo=True),
    "GHP_Water": m_water,
    "GHP_Leaf": m_leaf,
    "GHP_Glow": m_glow,
}


def master(slot, rebuild=False):
    name = "M_" + slot
    path = MATS + "/" + name
    mat = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
    if mat is not None and not rebuild:
        return mat
    if mat is None:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())
    else:
        MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("used_with_niagara_mesh_particles", True)
    MASTERS[slot](mat)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat, False)
    return mat


def intact_material(slot):
    return KIT_MATS + "/M_GH_GlassPane" if slot == GLASS_SLOT else MATS + "/M_" + slot


def field_instance(slot):
    return KIT_MATS + "/MI_GH_Glass_HolesField" if slot == GLASS_SLOT else MATS + "/MI_" + slot + "_HolesField"


def step_materials(rebuild=False):
    out = {}
    for slot in MASTERS:
        master(slot, rebuild)
        field = F.field_master_for(MATS + "/M_" + slot, rebuild=rebuild)
        path = field_instance(slot)
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            path.split("/")[-1], MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, field)
        rebar, inner, darken = HOLE[slot]
        MEL.set_material_instance_scalar_parameter_value(mi, F.REBAR, float(rebar))
        MEL.set_material_instance_scalar_parameter_value(mi, F.INNER_DARKEN, float(darken))
        MEL.set_material_instance_vector_parameter_value(mi, F.INNER_COLOR, unreal.LinearColor(inner[0], inner[1], inner[2], 1.0))
        overrides = mi.get_editor_property("base_property_overrides")
        overrides.set_editor_property("override_two_sided", True)
        overrides.set_editor_property("two_sided", True)
        mi.set_editor_property("base_property_overrides", overrides)
        MEL.update_material_instance(mi)
        EAL.save_loaded_asset(mi, False)
        out[slot] = (intact_material(slot), path)
    if not EAL.does_asset_exist(field_instance(GLASS_SLOT)):
        raise RuntimeError("kit glass hole instance missing: run gh_r2_build.step_materials() first")
    return out


# ===================================================================================================== import
def step_import(only=None, force=False):
    spec = load_spec()
    names = [n for n in spec if not only or n in only]
    todo = [n for n in names if force or not EAL.does_asset_exist(HOME + "/" + n)]
    log = ["skipped (exists): %d" % (len(names) - len(todo))]
    if todo:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
        try:
            for name in todo:
                ui = unreal.FbxImportUI()
                ui.set_editor_property("import_mesh", True)
                ui.set_editor_property("import_as_skeletal", False)
                ui.set_editor_property("import_materials", False)
                ui.set_editor_property("import_textures", False)
                ui.set_editor_property("import_animations", False)
                ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
                data = ui.get_editor_property("static_mesh_import_data")
                data.set_editor_property("combine_meshes", True)
                data.set_editor_property("auto_generate_collision", False)
                data.set_editor_property("one_convex_hull_per_ucx", True)
                data.set_editor_property("generate_lightmap_u_vs", True)
                data.set_editor_property("build_nanite", False)
                data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
                data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
                task = unreal.AssetImportTask()
                task.filename = SRC + "ue_out/" + name + ".fbx"
                task.destination_path = HOME
                task.destination_name = name
                task.automated = True
                task.save = False
                task.replace_existing = True
                task.options = ui
                unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        finally:
            unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name in names:
        mesh = unreal.load_asset(HOME + "/" + name)
        if mesh is None:
            log.append(name + ": NOT IMPORTED")
            continue
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            slot = str(sm.get_editor_property("material_slot_name"))
            mat = unreal.load_asset(intact_material(slot)) if (slot in MASTERS or slot == GLASS_SLOT) else None
            if mat is None:
                log.append("%s: slot %d has an unknown name '%s'" % (name, i, slot))
                continue
            mesh.set_material(i, mat)
        mesh.set_editor_property("light_map_coordinate_index", 1)
        mesh.set_editor_property("light_map_resolution", 128)
        mesh.modify()
        log.append("%s ok, saved=%s" % (name, EAL.save_asset(mesh.get_path_name(), False)))
    return log


# ================================================================================================== Blueprints
def ensure_piece(name, mesh_name, health, aim):
    path = HOME + "/" + name
    bp = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(GW.SOURCE_BP, path)
    if bp is None:
        raise RuntimeError("could not create " + path)
    comp = GW._mesh_template(bp)
    comp.set_editor_property("static_mesh", unreal.load_asset(HOME + "/" + mesh_name))
    comp.set_editor_property("override_materials", [])
    comp.set_editor_property("relative_location", unreal.Vector(0, 0, 0))
    comp.set_editor_property("relative_rotation", unreal.Rotator(0, 0, 0))
    comp.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
    comp.set_editor_property("receives_decals", False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("health", float(health))
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(float(x), float(y), float(z)) for x, y, z in aim])
    return bp


def step_pieces(save=True, only=None):
    done = []
    for mesh_name, spec in load_spec().items():
        if spec["group"] not in R2.GROUPS or (only and mesh_name not in only):
            continue
        args, nav_area, debris_kinds, sound = R2.GROUPS[spec["group"]]
        name, health = bp_name(mesh_name), HEALTH[mesh_name]
        bp = ensure_piece(name, mesh_name, health, spec["aim_cm"])
        thickness = float(spec["thickness_cm"])
        extra = " ".join("%s=%s" % kv for kv in args.items())
        line = ";".join("%d,%d" % (round(x), round(y)) for x, y in spec["path_cm"])
        field = "|".join(field_instance(slot) for slot in spec["slots"])
        debris = "|".join(R2.HOME + "/" + m for kind in debris_kinds for m in R2.DEBRIS[kind])
        command = ("RTS.WallBreach.ConfigureRusWall Blueprint=%s/%s Materials=%s Path=%s Thickness=%d NavHalfDepth=%d %s "
                   "SetDebris=%s NavArea=%s Dust=%s Sound=%s Attenuation=%s Concurrency=%s%s"
                   % (HOME, name, field, line, thickness, thickness / 2.0 + 15.0, extra, debris, nav_area, GW.DUST,
                      sound, GW.ATTENUATION, GW.CONCURRENCY, "" if save else " NoSave=1"))
        unreal.log_warning("GH_PROPS " + command)
        unreal.SystemLibrary.execute_console_command(None, command)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("health", float(health))
        if save:
            EAL.save_loaded_asset(bp, False)
        done.append(name)
    return done


def step_health():
    spec = load_spec()
    pieces = [m for m, s in spec.items() if s["group"] in R2.GROUPS]
    table = unreal.load_asset(DT_PATH) if EAL.does_asset_exist(DT_PATH) else EAL.duplicate_asset(R2.SHARED_DT, DT_PATH)
    wanted = {row_name(m): HEALTH[m] for m in pieces}
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(
            table, json.dumps([{"Name": n, "Health": h} for n, h in wanted.items()])):
        raise RuntimeError("could not fill " + DT_PATH)
    after = {row["Name"]: row["Health"] for row in json.loads(table.export_to_json_string())}
    if after != wanted:
        raise RuntimeError("table holds %s, wanted %s" % (after, wanted))
    EAL.save_loaded_asset(table, False)
    entries = []
    for mesh in pieces:
        for graph in ("EventGraph", "UserConstructionScript"):
            for node in ["K2Node_GetDataTableRow_%d" % i for i in range(6)]:
                entries.append({"blueprint": HOME + "/" + bp_name(mesh),
                                "edits": [{"graph": graph, "node": node, "pin": "DataTable",
                                           "value": DT_PATH + "." + DT_PATH.split("/")[-1]},
                                          {"graph": graph, "node": node, "pin": "RowName", "value": row_name(mesh)}]})
    json.dump(entries, open(EDITS, "w"), indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.Blueprint.SetPinDefaults " + EDITS)
    return after


def verify(lines=True):
    out, bad = [], []
    for name, want in load_spec().items():
        mesh = unreal.load_asset(HOME + "/" + name) if EAL.does_asset_exist(HOME + "/" + name) else None
        if mesh is None:
            bad.append(name + ": missing")
            continue
        box = mesh.get_bounding_box()
        lo, hi = want["min_cm"], want["max_cm"]
        err = max(abs(box.min.x - lo[0]), abs(box.max.x - hi[0]), abs(box.min.y - lo[1]), abs(box.max.y - hi[1]),
                  abs(box.min.z - lo[2]), abs(box.max.z - hi[2]))
        tris = mesh.get_num_triangles(0)
        pairs = []
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            m = mesh.get_material(i)
            pairs.append(str(sm.get_editor_property("material_slot_name")) + "=" + (m.get_name() if m else "None"))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        if err > 2.0:
            bad.append("%s: bounds off by %.1f cm" % (name, err))
        if abs(tris - want["tris"]) > 2:
            bad.append("%s: %d triangles, wanted %d" % (name, tris, want["tris"]))
        if [p.split("=")[0] for p in pairs] != want["slots"]:
            bad.append("%s: slots %s, wanted %s" % (name, pairs, want["slots"]))
        if any(p.endswith("=None") or p.endswith("=WorldGridMaterial") for p in pairs):
            bad.append("%s: unbound slot %s" % (name, pairs))
        if hulls != want["hulls"]:
            bad.append("%s: hulls %d of %d" % (name, hulls, want["hulls"]))
        extra = ""
        if want["group"] in R2.GROUPS:
            bp_path = HOME + "/" + bp_name(name)
            if not EAL.does_asset_exist(bp_path):
                bad.append(bp_name(name) + ": Blueprint missing")
            else:
                cdo = unreal.get_default_object(unreal.load_asset(bp_path).generated_class())
                extra = " bp health %.0f" % cdo.get_editor_property("health")
        out.append("%s (%.0f x %.0f x %.0f) tris %d hulls %d %s%s" % (
            name, box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z, tris, hulls, " ".join(pairs), extra))
    return "\n".join((out if lines else []) + ["%d meshes checked" % len(out), "PROBLEMS: %s" % (bad or "none")])


def run(only=None, force=False, save=True, rebuild=False):
    os.makedirs(OUT, exist_ok=True)
    report = {"textures": step_textures()}
    report["materials"] = step_materials(rebuild)
    report["import"] = step_import(only, force)
    report["pieces"] = step_pieces(save, only)
    report["health"] = step_health() if save else "skipped (NoSave)"
    report["verify"] = verify()
    json.dump(report, open(REPORT, "w"), indent=1)
    return json.dumps(report, indent=1)
