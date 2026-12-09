"""SK_Domruine kit round 4: stained-glass window wall modules and fallen roof wreckage (2026-12-09).

Imports the FBX of gen_dom_r4.py and makes their materials. Run in the live editor (never `py <file>`; no level is
opened, loaded or saved; nothing is placed):

    import importlib, dom_r4_build; importlib.reload(dom_r4_build)
    print(dom_r4_build.run())                                   # materials + meshes that do not exist yet + verify
    print(dom_r4_build.run(only=["SM_Dom_Window_H16_A"]))
    print(dom_r4_build.run(only=[...], force=True))             # reimport over existing meshes
    print(dom_r4_build.run(only=["-"], rebuild=["Glass"]))      # rebuild a material of this kit in place, no import
    print(dom_r4_build.verify())                                # read-only

Only assets inside HOME are created and saved, one by one. Shared materials (the ruin kit's wall / rubble instances,
the ritual kit's charred wood) are only assigned, never saved.
Source: BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/gen_dom_r4.py -> r4_out/*.fbx, dom_r4_kit.json (the
generator copies the json next to this file: the editor's python bridge only reads inside the project).
Slots are mapped by NAME (see SLOT_MATS). Legacy FBX import (Interchange off) keeps the UCX hulls, one convex each.

M_DomR4_Glass: unlit, opaque, two sided. Emissive = vertex colour x Strength (GLASS_STRENGTH); UV0 runs 0..1 over every pane and the
outer LeadWidth of it is drawn as the lead came; PaneFalloff darkens a pane towards its rim.
"""
import json

import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/"
KIT_COPY = "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_r4_kit.json"
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
HOME = ENV + "Berlin/Dom/R4"
SLOT_MATS = {
    "M_BerlinRuin_Wall": ENV + "Berlin/RuinKit/Materials/MI_BerlinRuin_Wall",          # as dom_map_build.step_kit
    "M_BerlinRuin_Rubble": ENV + "Berlin/RuinKit/Materials/MI_BerlinRuin_Rubble",
    "CharWood": ENV + "Berlin/Dom/Ritual/M_DomRitual_CharWood",
    "Glass": HOME + "/M_DomR4_Glass",
    "Lead": HOME + "/M_DomR4_Lead",
    "Roof": HOME + "/M_DomR4_Roof",
}
OWN = ("Glass", "Lead", "Roof")
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty
GLASS_STRENGTH = 1.6        # 3.0 washed the colours out (red -> orange, cobalt -> pale blue) at the map's fixed exposure
REBUILD = []                # slots step_materials is rebuilding in place (run(rebuild=[...]))


def load_kit():
    try:
        return json.load(open(SRC + "dom_r4_kit.json"))
    except (PermissionError, FileNotFoundError, OSError):
        return json.load(open(KIT_COPY))


def _node(mat, cls, x, y, **props):
    n = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def _vec(mat, name, rgb, x, y):
    return _node(mat, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                 default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))


def _scalar(mat, name, v, x, y):
    return _node(mat, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)


def _link(a, b, pin, out=""):
    assert MEL.connect_material_expressions(a, out, b, pin), "link failed: %s -> %s.%s" % (a, b, pin)


def _finished(mat):
    return (MEL.get_material_property_input_node(mat, MP.MP_BASE_COLOR) is not None or
            MEL.get_material_property_input_node(mat, MP.MP_EMISSIVE_COLOR) is not None)


def _new_material(slot):
    """New material, or the unwired leftover of a failed build of this script, emptied."""
    path = SLOT_MATS[slot]
    if EAL.does_asset_exist(path):
        mat = unreal.load_asset(path)
        assert REBUILD or not _finished(mat)
        for _ in range(12):                     # one call leaves about half of the nodes behind
            if MEL.get_num_material_expressions(mat) == 0:
                break
            MEL.delete_all_material_expressions(mat)
        assert MEL.get_num_material_expressions(mat) == 0
        return mat
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(path.rsplit("/", 1)[1], HOME, unreal.Material, unreal.MaterialFactoryNew())
    assert mat is not None, "could not create material " + slot
    return mat


def build_glass():
    mat = _new_material("Glass")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)
    vc = _node(mat, unreal.MaterialExpressionVertexColor, -1300, -300)
    strength = _scalar(mat, "Strength", GLASS_STRENGTH, -1300, -100)
    glow = _node(mat, unreal.MaterialExpressionMultiply, -1000, -250)
    _link(vc, glow, "A")
    _link(strength, glow, "B")
    # rim = 0 in the middle of a pane, 1 on its border
    uv = _node(mat, unreal.MaterialExpressionTextureCoordinate, -1900, 250, coordinate_index=0)
    off = _node(mat, unreal.MaterialExpressionSubtract, -1700, 250, const_b=0.5)
    _link(uv, off, "A")
    ab = _node(mat, unreal.MaterialExpressionAbs, -1550, 250)
    _link(off, ab, "")
    mu = _node(mat, unreal.MaterialExpressionComponentMask, -1400, 200, r=True, g=False, b=False, a=False)
    mv = _node(mat, unreal.MaterialExpressionComponentMask, -1400, 330, r=False, g=True, b=False, a=False)
    _link(ab, mu, "")
    _link(ab, mv, "")
    mx = _node(mat, unreal.MaterialExpressionMax, -1230, 250)
    _link(mu, mx, "A")
    _link(mv, mx, "B")
    rim = _node(mat, unreal.MaterialExpressionMultiply, -1090, 250, const_b=2.0)
    _link(mx, rim, "A")
    # pane falloff: 1 - PaneFalloff * rim^2
    rim2 = _node(mat, unreal.MaterialExpressionMultiply, -900, 80)
    _link(rim, rim2, "A")
    _link(rim, rim2, "B")
    fall = _scalar(mat, "PaneFalloff", 0.3, -900, 200)
    f1 = _node(mat, unreal.MaterialExpressionMultiply, -740, 100)
    _link(rim2, f1, "A")
    _link(fall, f1, "B")
    f2 = _node(mat, unreal.MaterialExpressionOneMinus, -600, 100)
    _link(f1, f2, "")
    pane = _node(mat, unreal.MaterialExpressionMultiply, -450, -150)
    _link(glow, pane, "A")
    _link(f2, pane, "B")
    # lead came: saturate((rim - (1 - LeadWidth)) * 60)
    lw = _scalar(mat, "LeadWidth", 0.1, -1090, 450)
    inv = _node(mat, unreal.MaterialExpressionOneMinus, -930, 450)
    _link(lw, inv, "")
    d = _node(mat, unreal.MaterialExpressionSubtract, -780, 380)
    _link(rim, d, "A")
    _link(inv, d, "B")
    sharp = _node(mat, unreal.MaterialExpressionMultiply, -640, 380, const_b=60.0)
    _link(d, sharp, "A")
    lead = _node(mat, unreal.MaterialExpressionSaturate, -500, 380)
    _link(sharp, lead, "")
    leadcol = _vec(mat, "LeadColor", (0.004, 0.004, 0.005), -500, 550)
    out = _node(mat, unreal.MaterialExpressionLinearInterpolate, -250, 0)
    _link(pane, out, "A")
    _link(leadcol, out, "B")
    _link(lead, out, "Alpha")
    assert MEL.connect_material_property(out, "", MP.MP_EMISSIVE_COLOR)
    return mat


def build_plain(slot, ca, cb, rough, metal, copper=None):
    """Plain parameter material: two colours blended by world-position noise. copper = verdigris colour, blended
    in by vertex colour G (the roof's copper sheets)."""
    mat = _new_material(slot)
    wp = _node(mat, unreal.MaterialExpressionWorldPosition, -1100, 0)
    noise = _node(mat, unreal.MaterialExpressionNoise, -850, 0, scale=0.02, quality=1, levels=2, output_min=0.0,
                  output_max=1.0, turbulence=False)
    _link(wp, noise, "World Position")
    a = _vec(mat, "Color", ca, -850, -420)
    b = _vec(mat, "ColorVariation", cb, -850, -220)
    lerp = _node(mat, unreal.MaterialExpressionLinearInterpolate, -550, -250)
    _link(a, lerp, "A")
    _link(b, lerp, "B")
    _link(noise, lerp, "Alpha")
    base = lerp
    if copper:
        vc = _node(mat, unreal.MaterialExpressionVertexColor, -850, 250)
        cu = _vec(mat, "CopperColor", copper, -850, 450)
        dim = _node(mat, unreal.MaterialExpressionAdd, -700, 620, const_b=0.5)        # noise also mottles the copper
        _link(noise, dim, "A")
        cud = _node(mat, unreal.MaterialExpressionMultiply, -550, 500)
        _link(cu, cud, "A")
        _link(dim, cud, "B")
        mix = _node(mat, unreal.MaterialExpressionLinearInterpolate, -300, -100)
        _link(lerp, mix, "A")
        _link(cud, mix, "B")
        _link(vc, mix, "Alpha", "G")
        base = mix
    assert MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    assert MEL.connect_material_property(_scalar(mat, "Roughness", rough, -280, 150), "", MP.MP_ROUGHNESS)
    assert MEL.connect_material_property(_scalar(mat, "Metallic", metal, -280, 250), "", MP.MP_METALLIC)
    return mat


def step_materials(rebuild=()):
    """Create this kit's own materials that do not exist yet (rebuild = slots of OWN to rebuild in place); load the
    shared ones. Returns ({slot: material}, log)."""
    mats, made = {}, []
    REBUILD[:] = [s for s in rebuild if s in OWN]
    for slot, path in SLOT_MATS.items():
        if slot not in OWN:
            mats[slot] = unreal.load_asset(path)
            assert mats[slot] is not None, "missing shared material " + path
            continue
        if slot not in REBUILD and EAL.does_asset_exist(path) and _finished(unreal.load_asset(path)):
            mats[slot] = unreal.load_asset(path)
            continue
        if slot == "Glass":
            mat = build_glass()
        elif slot == "Lead":
            mat = build_plain(slot, (0.020, 0.020, 0.024), (0.034, 0.032, 0.030), 0.55, 0.6)
        else:
            mat = build_plain(slot, (0.030, 0.034, 0.042), (0.016, 0.018, 0.022), 0.5, 0.0, copper=(0.04, 0.095, 0.075))
        MEL.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
        MEL.layout_material_expressions(mat)
        MEL.recompile_material(mat)
        ok = EAL.save_asset(path, False)
        made.append("%s saved=%s" % (path, ok))
        mats[slot] = mat
    return mats, made


def step_import(mats, only=None, force=False):
    kit = load_kit()
    names = [n for n in kit["meshes"] if not only or n in only]
    todo = [n for n in names if force or not EAL.does_asset_exist(HOME + "/" + n)]
    log = ["skipped (exists): %d" % (len(names) - len(todo))]
    if not todo:
        return log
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
            data.set_editor_property("generate_lightmap_u_vs", False)
            data.set_editor_property("build_nanite", False)
            data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
            data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
            task = unreal.AssetImportTask()
            task.filename = SRC + "r4_out/" + name + ".fbx"
            task.destination_path = HOME
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = bool(force)
            task.options = ui
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name in todo:
        mesh = unreal.load_asset(HOME + "/" + name)
        if mesh is None:
            log.append(name + ": NOT IMPORTED")
            continue
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            slot = str(sm.get_editor_property("material_slot_name"))
            if slot in mats:
                mesh.set_material(i, mats[slot])
            else:
                log.append("%s: slot %d has an unknown name '%s'" % (name, i, slot))
        mesh.set_editor_property("light_map_coordinate_index", 1)
        mesh.set_editor_property("light_map_resolution", 64)
        mesh.modify()
        ok = EAL.save_asset(mesh.get_path_name(), False)
        log.append("%s imported, saved=%s" % (name, ok))
    return log


def verify(only=None, lines=False):
    """Read-only: every mesh against dom_r4_kit.json (bounds, triangles, slots -> materials, hulls, vertex colours)."""
    kit = load_kit()
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    out, bad = [], []
    for slot in OWN:
        path = SLOT_MATS[slot]
        mat = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
        if mat is None:
            bad.append("material missing: " + slot)
        elif not MEL.has_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES):
            bad.append("material without instanced-static-mesh usage: " + slot)
    for name, want in kit["meshes"].items():
        if only and name not in only:
            continue
        mesh = unreal.load_asset(HOME + "/" + name) if EAL.does_asset_exist(HOME + "/" + name) else None
        if mesh is None:
            bad.append(name + ": missing")
            continue
        box = mesh.get_bounding_box()
        lo, hi = [[v * 100.0 for v in p] for p in want["bounds_m_unreal"]]
        err = max(abs(box.min.x - lo[0]), abs(box.max.x - hi[0]), abs(box.min.y - lo[1]), abs(box.max.y - hi[1]),
                  abs(box.min.z - lo[2]), abs(box.max.z - hi[2]))
        tris = mesh.get_num_triangles(0)
        pairs = []
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            slot = str(sm.get_editor_property("material_slot_name"))
            m = mesh.get_material(i)
            mname = m.get_name() if m else "None"
            pairs.append(slot + "=" + mname)
            if slot not in SLOT_MATS or mname != SLOT_MATS[slot].rsplit("/", 1)[1]:
                bad.append("%s: slot %s has %s" % (name, slot, mname))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        vc = sub.has_vertex_colors(mesh)
        if err > 1.0:
            bad.append("%s: bounds off by %.1f cm" % (name, err))
        if tris != want["tris"]:
            bad.append("%s: %d triangles, wanted %d" % (name, tris, want["tris"]))
        if [p.split("=")[0] for p in pairs] != want["slots"]:
            bad.append("%s: slots %s, wanted %s" % (name, pairs, want["slots"]))
        if hulls != want["hulls"] or not vc:
            bad.append("%s: hulls %d of %d, vertex colours %s" % (name, hulls, want["hulls"], vc))
        out.append("%s (%.0f, %.0f, %.0f) tris %d hulls %d %s" % (
            name, box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z, tris, hulls, " ".join(pairs)))
    head = "%d meshes checked" % len(out)
    return "\n".join((out if lines else []) + [head, "PROBLEMS: %s" % (bad or "none")])


def run(only=None, force=False, rebuild=()):
    mats, made = step_materials(rebuild)
    log = step_import(mats, only, force)
    for slot in OWN:                        # first use on a mesh can set usage flags on this kit's own materials
        EAL.save_asset(SLOT_MATS[slot], True)
    return "\n".join(made + log + [verify(only)])
