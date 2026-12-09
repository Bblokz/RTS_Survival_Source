"""SK_Domruine "bone and ritual" dressing kit: import the FBX of gen_dom_ritual.py and make their materials (2026-12-09).

Run in the live editor (never `py <file>`; no level is opened, loaded or saved; nothing is placed):

    g = {}; exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_ritual_build.py").read(), g)
    print(g["run"]())                      # materials + import of the meshes that do not exist yet + verify
    print(g["run"](only=["SM_Dom_Brazier"]))
    print(g["verify"]())                   # read-only

Re-runnable: an asset that already exists is never overwritten or reimported (delete it by hand to rebuild it).
Only assets inside HOME are created and saved, one by one.
Source: BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/gen_dom_ritual.py -> ritual_out/*.fbx, dom_ritual_kit.json.
Slots are mapped by NAME: Bone, CharWood, Wax, Flame, Iron, Stone, Crow -> M_DomRitual_<slot>.
"""
import json

import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/"
KIT_COPY = "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_ritual_kit.json"   # copy of SRC's
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Ritual"
SLOTS = ("Bone", "CharWood", "Wax", "Flame", "Iron", "Stone", "Crow")
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty

# slot: colour A, colour B (world-position noise blends them), roughness, metallic, emissive factor of the base colour
SURFACE = {
    "Bone": ((0.36, 0.30, 0.20), (0.13, 0.10, 0.065), 0.82, 0.0, 0.0),   # dirty, not chalk white at night
    "CharWood": ((0.030, 0.022, 0.016), (0.012, 0.010, 0.009), 0.9, 0.0, 0.0),
    "Wax": ((0.66, 0.58, 0.40), (0.50, 0.42, 0.27), 0.55, 0.0, 0.05),
    "Iron": ((0.050, 0.032, 0.024), (0.12, 0.050, 0.026), 0.8, 0.15, 0.0),
    "Stone": ((0.48, 0.47, 0.43), (0.33, 0.32, 0.29), 0.85, 0.0, 0.0),
    "Crow": ((0.012, 0.014, 0.024), (0.020, 0.024, 0.040), 0.5, 0.0, 0.0),
}


def load_kit():
    """dom_ritual_kit.json; the editor's MCP python bridge only reads inside the project, so a copy lives here."""
    try:
        return json.load(open(SRC + "dom_ritual_kit.json"))
    except PermissionError:
        return json.load(open(KIT_COPY))


def mat_path(slot):
    return HOME + "/M_DomRitual_" + slot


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
    """A material of this kit is finished once its colour output is wired (a failed build leaves it unwired)."""
    return (MEL.get_material_property_input_node(mat, MP.MP_BASE_COLOR) is not None or
            MEL.get_material_property_input_node(mat, MP.MP_EMISSIVE_COLOR) is not None)


def _new_material(slot):
    """New material, or the unwired leftover of a failed build of this script, emptied."""
    if EAL.does_asset_exist(mat_path(slot)):
        mat = unreal.load_asset(mat_path(slot))
        assert not _finished(mat)
        MEL.delete_all_material_expressions(mat)
        return mat
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_DomRitual_" + slot, HOME, unreal.Material, unreal.MaterialFactoryNew())
    assert mat is not None, "could not create material " + slot
    return mat


def build_surface(slot):
    ca, cb, rough, metal, emis = SURFACE[slot]
    mat = _new_material(slot)
    wp = _node(mat, unreal.MaterialExpressionWorldPosition, -1100, 0)
    noise = _node(mat, unreal.MaterialExpressionNoise, -850, 0, scale=0.035, quality=1, levels=2, output_min=0.0,
                  output_max=1.0, turbulence=False)
    _link(wp, noise, "World Position")
    a = _vec(mat, "Color", ca, -850, -420)
    b = _vec(mat, "ColorVariation", cb, -850, -220)
    lerp = _node(mat, unreal.MaterialExpressionLinearInterpolate, -550, -250)
    _link(a, lerp, "A")
    _link(b, lerp, "B")
    _link(noise, lerp, "Alpha")
    base = lerp
    if slot == "Stone":                                   # vertex colour R = soot (scorched headstone top), else 0
        vc = _node(mat, unreal.MaterialExpressionVertexColor, -850, 250)
        soot = _scalar(mat, "SootStrength", 0.9, -850, 450)
        ms = _node(mat, unreal.MaterialExpressionMultiply, -600, 300)
        _link(vc, ms, "A", "R")
        _link(soot, ms, "B")
        inv = _node(mat, unreal.MaterialExpressionOneMinus, -430, 300)
        _link(ms, inv, "")
        mul = _node(mat, unreal.MaterialExpressionMultiply, -280, -100)
        _link(lerp, mul, "A")
        _link(inv, mul, "B")
        base = mul
    assert MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    assert MEL.connect_material_property(_scalar(mat, "Roughness", rough, -280, 150), "", MP.MP_ROUGHNESS)
    assert MEL.connect_material_property(_scalar(mat, "Metallic", metal, -280, 250), "", MP.MP_METALLIC)
    if emis > 0.0:
        e = _scalar(mat, "SelfLight", emis, -500, 520)
        me = _node(mat, unreal.MaterialExpressionMultiply, -280, 450)
        _link(base, me, "A")
        _link(e, me, "B")
        assert MEL.connect_material_property(me, "", MP.MP_EMISSIVE_COLOR)
    return mat


def build_flame():
    """Unlit emissive. Flicker phase = absolute world position, so flames inside one mesh / instance differ."""
    mat = _new_material("Flame")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    col = _vec(mat, "Color", (1.0, 0.42, 0.07), -700, -300)
    strength = _scalar(mat, "Strength", 25.0, -700, -100)
    speed = _scalar(mat, "FlickerSpeed", 1.7, -1500, 150)             # cycles per second
    amount = _scalar(mat, "Flicker", 0.35, -700, 420)                 # 0 = steady, 1 = dips to black
    wp = _node(mat, unreal.MaterialExpressionWorldPosition, -1500, 420)
    dirv = _node(mat, unreal.MaterialExpressionConstant3Vector, -1500, 620,
                 constant=unreal.LinearColor(0.031, 0.043, 0.019, 0.0))
    phase = _node(mat, unreal.MaterialExpressionDotProduct, -1280, 480)
    _link(wp, phase, "A")
    _link(dirv, phase, "B")
    time = _node(mat, unreal.MaterialExpressionTime, -1500, 300)
    ts = _node(mat, unreal.MaterialExpressionMultiply, -1280, 220)
    _link(time, ts, "A")
    _link(speed, ts, "B")
    waves = []
    for k, (tm, pm) in enumerate(((1.0, 1.0), (2.37, 0.61))):         # two beating sines, both phase-shifted
        t = _node(mat, unreal.MaterialExpressionMultiply, -1100, 200 + 220 * k, const_b=tm)
        _link(ts, t, "A")
        p = _node(mat, unreal.MaterialExpressionMultiply, -1100, 300 + 220 * k, const_b=pm)
        _link(phase, p, "A")
        s = _node(mat, unreal.MaterialExpressionAdd, -950, 250 + 220 * k)
        _link(t, s, "A")
        _link(p, s, "B")
        sn = _node(mat, unreal.MaterialExpressionSine, -820, 250 + 220 * k, period=1.0)
        _link(s, sn, "")
        h = _node(mat, unreal.MaterialExpressionMultiply, -700, 250 + 220 * k, const_b=0.5)   # -> 0..1
        _link(sn, h, "A")
        hh = _node(mat, unreal.MaterialExpressionAdd, -580, 250 + 220 * k, const_b=0.5)
        _link(h, hh, "A")
        waves.append(hh)
    dip = _node(mat, unreal.MaterialExpressionMultiply, -430, 330)
    _link(waves[0], dip, "A")
    _link(waves[1], dip, "B")
    da = _node(mat, unreal.MaterialExpressionMultiply, -300, 380)
    _link(dip, da, "A")
    _link(amount, da, "B")
    flick = _node(mat, unreal.MaterialExpressionOneMinus, -170, 380)
    _link(da, flick, "")
    cs = _node(mat, unreal.MaterialExpressionMultiply, -430, -200)
    _link(col, cs, "A")
    _link(strength, cs, "B")
    out = _node(mat, unreal.MaterialExpressionMultiply, -60, -100)
    _link(cs, out, "A")
    _link(flick, out, "B")
    assert MEL.connect_material_property(out, "", MP.MP_EMISSIVE_COLOR)
    return mat


def step_materials():
    """Create the materials that do not exist yet. Returns {slot: material}."""
    mats, made = {}, []
    for slot in SLOTS:
        path = mat_path(slot)
        if EAL.does_asset_exist(path) and _finished(unreal.load_asset(path)):
            mats[slot] = unreal.load_asset(path)
            continue
        mat = build_flame() if slot == "Flame" else build_surface(slot)
        MEL.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
        MEL.layout_material_expressions(mat)
        MEL.recompile_material(mat)
        ok = EAL.save_asset(path, False)
        made.append("%s saved=%s" % (path, ok))
        mats[slot] = mat
    return mats, made


def step_import(mats, only=None):
    kit = load_kit()
    names = [n for n in kit["meshes"] if not only or n in only]
    todo = [n for n in names if not EAL.does_asset_exist(HOME + "/" + n)]
    log = ["skipped (exists): %s" % [n for n in names if n not in todo]]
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
            data.set_editor_property("generate_lightmap_u_vs", False)
            data.set_editor_property("build_nanite", False)
            data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
            data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
            task = unreal.AssetImportTask()
            task.filename = SRC + "ritual_out/" + name + ".fbx"
            task.destination_path = HOME
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = False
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
        ok = EAL.save_asset(mesh.get_path_name(), False)
        log.append("%s imported, saved=%s" % (name, ok))
    return log


def verify(only=None):
    """Read-only: every mesh against dom_ritual_kit.json (bounds, triangles, slots -> materials, collision, Nanite)."""
    kit = load_kit()
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    lines, bad = [], []
    for slot in SLOTS:
        mat = unreal.load_asset(mat_path(slot)) if EAL.does_asset_exist(mat_path(slot)) else None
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
        lo, hi = want["min_cm"], want["max_cm"]
        err = max(abs(box.min.x - lo[0]), abs(box.max.x - hi[0]), abs(box.min.y - lo[1]), abs(box.max.y - hi[1]),
                  abs(box.min.z - lo[2]), abs(box.max.z - hi[2]))
        tris = mesh.get_num_triangles(0)
        pairs = []
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            slot = str(sm.get_editor_property("material_slot_name"))
            m = mesh.get_material(i)
            mname = m.get_name() if m else "None"
            pairs.append(slot + "=" + mname)
            if mname != "M_DomRitual_" + slot:
                bad.append("%s: slot %s has %s" % (name, slot, mname))
        coll = sub.get_simple_collision_count(mesh) + sub.get_convex_collision_count(mesh)
        nanite = mesh.get_editor_property("nanite_settings").get_editor_property("enabled")
        vc = sub.has_vertex_colors(mesh)
        if err > 1.0:
            bad.append("%s: bounds off by %.1f cm" % (name, err))
        if tris != want["tris"]:
            bad.append("%s: %d triangles, wanted %d" % (name, tris, want["tris"]))
        if [p.split("=")[0] for p in pairs] != want["slots"]:
            bad.append("%s: slots %s, wanted %s" % (name, pairs, want["slots"]))
        if coll or nanite or not vc:
            bad.append("%s: collision %d, nanite %s, vertex colours %s" % (name, coll, nanite, vc))
        lines.append("%s size (%.1f, %.1f, %.1f) min (%.1f, %.1f, %.1f) tris %d %s" % (
            name, box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z, box.min.x, box.min.y, box.min.z,
            tris, " ".join(pairs)))
    return "\n".join(lines + ["PROBLEMS: %s" % (bad or "none")])


def run(only=None):
    mats, made = step_materials()
    log = step_import(mats, only)
    for slot in SLOTS:                      # assigning to meshes dirties the materials (usage flags): save them again
        EAL.save_asset(mat_path(slot), True)
    return "\n".join(made + log + [verify(only)])
