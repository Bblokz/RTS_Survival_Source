"""Unreal side of the Berlin road pass (editor python, no numpy). Run inside the throwaway editor
(berlin_editor_server.py) with the map loaded:

    exec(open(".../rd_ue_build.py").read()); TAG = "Ger"; step_assets(); step_place(); step_land(); ...

Assets (shared by Ger_Berlin and Coop_Berlin) in /Game/RTS_Survival/Blueprints/Environment/Berlin/Roads:
    Textures/T_BerlinRoad_<M_A|D_A|S_A|Parts>_BC/_N/_M, M_BerlinRoad (opaque master), MI_BerlinRoad_<key>,
    Meshes/SM_BerlinRoad_<key>_<lane>_<nnn> (40 m road chunks: surface + kerbs + tram rails),
    Meshes/SM_BerlinRoadCrater_<key>_<lane>_<nn> (broken pavement slabs + thrown rubble round each crater)
Level actors: RD_<mesh> in folder Berlin/Roads/<lane>, RDDECAL_<crater> water-crater decals, replaced crater decals
moved to Berlin/Roads/ReplacedDecals and hidden.
"""
import json
import os

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/Saved/Berlin/roads"
ATLAS = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRoads/Concepts/atlas"
DIR = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads"
NOISE = "/Game/RTS_Survival/Textures/Noise/T_RTS_PackedNoise"
KEYS = ["M_A", "D_A", "S_A", "Parts", "Furn"]
mel = unreal.MaterialEditingLibrary
TC, TG = unreal.TextureCompressionSettings, unreal.TextureGroup

# Sett grade: brings the carriageway paving stones (mask = _M blue, rd_atlas.py) to the grey of the landscape's Film mix
# cobbles (MF_RTS_LS_BerlinFilm, Film_Cobble*). Same formula as there; the values differ because the source stones do.
# Brightness sits between the landscape cobbles' map average (0.731 would match it) and their bright patches (about 1.2).
# SettsGrade 0 (the master, Parts, Furn) = the plain texture. _M blue of Parts and Furn is a height, never a mask.
SETTS_DEFAULTS = {"SettsGrade": 0.0, "SettsSaturation": 0.35, "SettsContrast": 0.75, "SettsBrightness": 0.91,
                  "SettsLumaMid": 0.115}
SETTS_TINT = (1.037, 0.997, 0.921)
SETTS_INSTANCES = {     # key: (scalar overrides, tint override or None)
    "M_A": ({"SettsGrade": 1.0}, None),
    "D_A": ({"SettsGrade": 1.0}, None),
    "S_A": ({"SettsGrade": 1.0, "SettsContrast": 0.7, "SettsBrightness": 1.018, "SettsLumaMid": 0.09},
            (0.997, 1.004, 0.986)),     # brown field stones: another source colour, the same target
}
SETTS_CODE = """float L = max(dot(C, float3(0.299, 0.587, 0.114)), 0.002);
float3 G = lerp(L.xxx, C, Saturation) * pow(max(L / LumaMid, 0.05), Contrast - 1.0) * Brightness * Tint;
return lerp(C, G, saturate(Mask * Grade));"""


def mesh_dir():
    """Ger_Berlin meshes in Meshes/, other maps (Coop_Berlin: its own edited terrain) in Meshes_<TAG>/"""
    return DIR + "/Meshes" if TAG == "Ger" else "%s/Meshes_%s" % (DIR, TAG)


def plan_dir():
    return "%s/plan_%s" % (ROOT, TAG)


def load_plan():
    return json.load(open(plan_dir() + "/plan.json"))


def _sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


failures = []           # failed saves and failed graph connections; step_setts() stops on them


def _save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        failures.append("save failed (file held?): " + asset.get_path_name())


def _connect(a, a_pin, b, b_pin):
    if not mel.connect_material_expressions(a, a_pin, b, b_pin):
        failures.append("not connected: %s.%s -> %s.%s" % (a.get_name(), a_pin, b.get_name(), b_pin))


def _connect_property(a, a_pin, prop):
    if not mel.connect_material_property(a, a_pin, prop):
        failures.append("not connected: %s.%s -> %s" % (a.get_name(), a_pin, prop))


# ------------------------------------------------------------------ assets
def import_textures(keys=KEYS, sufs=("BC", "N", "M")):
    tasks = []
    for k in keys:
        for suf in sufs:
            t = unreal.AssetImportTask()
            t.filename = "%s/T_BerlinRoad_%s_%s.png" % (ATLAS, k, suf)
            t.destination_path = DIR + "/Textures"
            t.destination_name = "T_BerlinRoad_%s_%s" % (k, suf)
            t.replace_existing = True
            t.automated = True
            t.save = False
            tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for k in keys:
        for suf, comp, srgb, grp in (("BC", TC.TC_DEFAULT, True, TG.TEXTUREGROUP_WORLD),
                                     ("N", TC.TC_NORMALMAP, False, TG.TEXTUREGROUP_WORLD_NORMAL_MAP),
                                     ("M", TC.TC_MASKS, False, TG.TEXTUREGROUP_WORLD)):
            if suf not in sufs:
                continue
            tex = unreal.load_asset("%s/Textures/T_BerlinRoad_%s_%s" % (DIR, k, suf))
            tex.set_editor_property("compression_settings", comp)
            tex.set_editor_property("srgb", srgb)
            tex.set_editor_property("lod_group", grp)
            if k in ("D_A", "M_A", "S_A"):      # streamed at 64-512 px when zoomed out: stains and puddle stones vanish
                tex.set_editor_property("never_stream", True)
            _save(tex)
    print("textures ok")


def _node(mat, cls, x, y, **props):
    n = mel.create_material_expression(mat, getattr(unreal, cls), x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def _setts_grade(mat, bc, mk):
    """Custom node: the base colour with the masked paving stones graded. No extra sampler."""
    node = _node(mat, "MaterialExpressionCustom", -650, -300, description="Setts grade", code=SETTS_CODE,
                 output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for name in ("C", "Mask", "Grade", "Saturation", "Contrast", "Brightness", "LumaMid", "Tint"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    node.set_editor_property("inputs", inputs)
    links = [(bc, "RGB", "C"), (mk, "B", "Mask")]
    for i, (name, value) in enumerate(SETTS_DEFAULTS.items()):
        links.append((_node(mat, "MaterialExpressionScalarParameter", -1200, -900 + 90 * i, parameter_name=name,
                            default_value=value, group="Setts"), "", name[len("Setts"):]))
    links.append((_node(mat, "MaterialExpressionVectorParameter", -1200, -420, parameter_name="SettsTint",
                        default_value=unreal.LinearColor(*SETTS_TINT, 1.0), group="Setts"), "", "Tint"))
    for source, pin, name in links:
        _connect(source, pin, node, name)
    return node


def build_material():
    path = DIR + "/M_BerlinRoad"
    mat = unreal.load_asset(path)
    if mat is None:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_BerlinRoad", DIR, unreal.Material,
                                                                     unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    ST = unreal.MaterialSamplerType
    bc = _node(mat, "MaterialExpressionTextureSampleParameter2D", -900, -300, parameter_name="BaseColorMap",
               texture=unreal.load_asset(DIR + "/Textures/T_BerlinRoad_M_A_BC"), sampler_type=ST.SAMPLERTYPE_COLOR)
    nm = _node(mat, "MaterialExpressionTextureSampleParameter2D", -900, 0, parameter_name="NormalMap",
               texture=unreal.load_asset(DIR + "/Textures/T_BerlinRoad_M_A_N"), sampler_type=ST.SAMPLERTYPE_NORMAL)
    mk = _node(mat, "MaterialExpressionTextureSampleParameter2D", -900, 300, parameter_name="MaskMap",
               texture=unreal.load_asset(DIR + "/Textures/T_BerlinRoad_M_A_M"), sampler_type=ST.SAMPLERTYPE_MASKS)
    # large-scale variation so the 40 m repeats never line up: world-space noise darkens / dusts stretches
    wp = _node(mat, "MaterialExpressionWorldPosition", -1500, 600)
    mask = _node(mat, "MaterialExpressionComponentMask", -1300, 600, r=True, g=True, b=False, a=False)
    _connect(wp, "", mask, "")
    scale = _node(mat, "MaterialExpressionScalarParameter", -1300, 720, parameter_name="MacroScale",
                  default_value=1.0 / 3500.0)
    mul = _node(mat, "MaterialExpressionMultiply", -1100, 620)
    _connect(mask, "", mul, "A")
    _connect(scale, "", mul, "B")
    nz = _node(mat, "MaterialExpressionTextureSample", -900, 620, texture=unreal.load_asset(NOISE),
               sampler_type=ST.SAMPLERTYPE_MASKS)
    _connect(mul, "", nz, "UVs")
    lo = _node(mat, "MaterialExpressionScalarParameter", -700, 760, parameter_name="MacroDark", default_value=0.8)
    hi = _node(mat, "MaterialExpressionScalarParameter", -700, 860, parameter_name="MacroBright", default_value=1.08)
    lerp = _node(mat, "MaterialExpressionLinearInterpolate", -500, 700)
    _connect(lo, "", lerp, "A")
    _connect(hi, "", lerp, "B")
    _connect(nz, "R", lerp, "Alpha")
    tint = _node(mat, "MaterialExpressionVectorParameter", -700, -450, parameter_name="Tint",
                 default_value=unreal.LinearColor(1, 1, 1, 1))
    m1 = _node(mat, "MaterialExpressionMultiply", -500, -350)
    _connect(_setts_grade(mat, bc, mk), "", m1, "A")
    _connect(tint, "", m1, "B")
    m2 = _node(mat, "MaterialExpressionMultiply", -300, -300)
    _connect(m1, "", m2, "A")
    _connect(lerp, "", m2, "B")
    _connect_property(m2, "", unreal.MaterialProperty.MP_BASE_COLOR)
    _connect_property(nm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    _connect_property(mk, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    _connect_property(mk, "G", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mat.set_editor_property("used_with_nanite", True)
    if failures:
        raise RuntimeError("M_BerlinRoad not saved: %s" % failures)
    mel.recompile_material(mat)
    _save(mat)
    for k in KEYS:
        name = "MI_BerlinRoad_" + k
        mi = unreal.load_asset("%s/%s" % (DIR, name))
        if mi is None:
            mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", mat)
        for pname, suf in (("BaseColorMap", "BC"), ("NormalMap", "N"), ("MaskMap", "M")):
            mel.set_material_instance_texture_parameter_value(
                mi, pname, unreal.load_asset("%s/Textures/T_BerlinRoad_%s_%s" % (DIR, k, suf)))
        scalars, tint_value = SETTS_INSTANCES.get(k, ({}, None))
        for pname, value in scalars.items():
            mel.set_material_instance_scalar_parameter_value(mi, pname, value)
        if tint_value:
            mel.set_material_instance_vector_parameter_value(mi, "SettsTint", unreal.LinearColor(*tint_value, 1.0))
        mel.update_material_instance(mi)
        _save(mi)
    print("material done, failures: %d %s" % (len(failures), failures))


def step_setts():
    """Only the sett grade: the three road _M textures (blue = mask), the master and its instances. No mesh, no map.
    Off again: SettsGrade 0 on MI_BerlinRoad_M_A / D_A / S_A."""
    del failures[:]
    import_textures(list(SETTS_INSTANCES), ("M",))
    if failures:        # without the new mask the grade would read the old height and tint asphalt and slabs
        raise RuntimeError("stopped before the material: %s" % failures)
    build_material()
    if failures:
        raise RuntimeError("incomplete: %s" % failures)


def _assign_by_slot(mesh):
    """slot names come from the npz 'slots' list via Blender: MI_BerlinRoad_<key> / _Parts / _Furn"""
    for q, sm in enumerate(mesh.get_editor_property("static_materials")):
        nm = str(sm.get_editor_property("material_slot_name"))
        mi = unreal.load_asset("%s/%s" % (DIR, nm))
        if mi is None:
            unreal.log_warning("road mesh %s: no material %s" % (mesh.get_name(), nm))
            continue
        mesh.set_material(q, mi)


def assign_materials(filt=""):
    parts = unreal.load_asset(DIR + "/MI_BerlinRoad_Parts")
    n = 0
    for path in unreal.EditorAssetLibrary.list_assets(mesh_dir(), False, False):
        mesh = unreal.load_asset(path)
        if not isinstance(mesh, unreal.StaticMesh) or filt not in mesh.get_name():
            continue
        bits = mesh.get_name().split("_")
        mi = unreal.load_asset("%s/MI_BerlinRoad_%s_%s" % (DIR, bits[2], bits[3]))
        for q in range(len(mesh.get_editor_property("static_materials"))):
            mesh.set_material(q, mi if q == 0 else parts)
        _save(mesh)
        n += 1
    print("materials assigned", n)


def import_meshes(filt=""):
    fbx = plan_dir() + "/fbx"
    tasks = []
    for fn in sorted(os.listdir(fbx)):
        if not fn.endswith(".fbx") or filt not in fn:
            continue
        ui = unreal.FbxImportUI()
        ui.import_mesh = True
        ui.import_materials = False
        ui.import_textures = False
        ui.import_as_skeletal = False
        ui.import_animations = False
        sm = ui.static_mesh_import_data
        sm.combine_meshes = True
        sm.auto_generate_collision = False
        sm.generate_lightmap_u_vs = False
        sm.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
        sm.vertex_color_import_option = unreal.VertexColorImportOption.REPLACE     # edge distance, rd_edge.py
        sm.build_nanite = True
        t = unreal.AssetImportTask()
        t.filename = fbx + "/" + fn
        t.destination_path = mesh_dir()
        t.destination_name = fn[:-4]
        t.replace_existing = True
        t.automated = True
        t.save = False
        t.options = ui
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    n = 0
    for t in tasks:
        mesh = unreal.load_asset("%s/%s" % (mesh_dir(), t.destination_name))
        _assign_by_slot(mesh)
        _save(mesh)
        n += 1
    print("meshes imported", n)


def water_decal_mi(src):
    """darker child of a stock water-crater decal for the road craters (the brick / scorched ones have a pale ring)"""
    base = src.split("/")[-1]
    name = base.replace("MI_Decal_Crater_", "MI_BerlinRoadCrater_")
    path = "%s/Decals/%s" % (DIR, name)
    mi = unreal.load_asset(path)
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, DIR + "/Decals", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", unreal.load_asset(src))
    bright = 0.9 if "_Dirt_0" in base and "Scorched" not in base else 0.72
    mel.set_material_instance_scalar_parameter_value(mi, "BaseColour_Brightness", bright)
    mel.update_material_instance(mi)
    _save(mi)
    return mi


def delete_stale_meshes():
    plan = load_plan()
    keep = set(c["name"] for c in plan["chunks"]) | set(c["name"] for c in plan["craters"])
    gone = 0
    for path in unreal.EditorAssetLibrary.list_assets(mesh_dir(), False, False):
        name = path.split("/")[-1].split(".")[0]
        if name not in keep:
            unreal.EditorAssetLibrary.delete_asset(path.split(".")[0])
            gone += 1
    print("stale meshes deleted", gone)


def step_assets(textures=True):
    if textures:
        import_textures()
    build_material()
    import_meshes()


# ------------------------------------------------------------------ level
def _by_label(prefixes):
    return {a.get_actor_label(): a for a in _sub().get_all_level_actors()
            if a.get_actor_label().startswith(prefixes)}


def step_place():
    plan = load_plan()
    old = _by_label(("RD_", "RDDECAL_"))
    for a in old.values():
        _sub().destroy_actor(a)
    n = 0
    for item, crater in [(c, False) for c in plan["chunks"]] + [(c, True) for c in plan["craters"]]:
        mesh = unreal.load_asset("%s/%s" % (mesh_dir(), item["name"]))
        x, y, z = item["pivot"]
        a = _sub().spawn_actor_from_object(mesh, unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0))
        a.set_actor_label("RD_" + item["name"][3:])
        lane = item.get("folder") or item["name"].split("_", 4)[4].rsplit("_", 1)[0]
        a.set_folder_path("Berlin/Roads/" + lane)
        c = a.static_mesh_component
        c.set_collision_profile_name("NoCollision")
        c.set_editor_property("can_ever_affect_navigation", False)
        c.set_editor_property("cast_shadow", item.get("shadow", crater))
        c.set_editor_property("receives_decals", not crater)
        a.set_mobility(unreal.ComponentMobility.STATIC)
        n += 1
    for cr in plan["craters"]:
        rim = cr["pivot"][2]
        depth = rim - cr["z_floor"] + 140.0
        zc = (rim + cr["z_floor"]) / 2.0
        d = _sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(cr["x"], cr["y"], zc),
                                          unreal.Rotator(cr["decal_spin"], -90.0, 0.0))
        d.set_actor_label("RDDECAL_" + cr["name"].split("_", 2)[2])
        d.set_folder_path("Berlin/Roads/CraterDecals")
        dc = d.decal
        dc.set_decal_material(water_decal_mi(cr["mi"]))
        w = cr["decal_size"][1]
        dc.set_editor_property("decal_size", unreal.Vector(depth, w, w))
        dc.set_editor_property("sort_order", 5)
        n += 1
    # crater decals that stood where the road now runs (their picture would lie flat on the new surface)
    hide = set(plan["hide_decals"])
    folders = {e["l"]: e["f"] for e in json.load(open("%s/land_%s/decals.json" % (ROOT, TAG)))}
    moved = 0
    for a in _sub().get_all_level_actors():
        if not isinstance(a, unreal.DecalActor):
            continue
        lab = a.get_actor_label()
        if str(a.get_folder_path()) == "Berlin/Roads/ReplacedDecals" and lab not in hide and lab in folders:
            a.set_folder_path(folders[lab])            # hidden by an earlier plan, not by this one: restore
            a.set_actor_hidden_in_game(False)
            a.set_is_temporarily_hidden_in_editor(False)
            a.decal.set_visibility(True)
        if lab in hide:
            a.set_folder_path("Berlin/Roads/ReplacedDecals")
            a.set_actor_hidden_in_game(True)
            a.set_is_temporarily_hidden_in_editor(True)
            a.decal.set_visibility(False)
            moved += 1
    print("placed", n, "hidden old decals", moved)


def _landscape():
    return [a for a in _sub().get_all_level_actors() if isinstance(a, unreal.Landscape)][0]


def step_land():
    land = _landscape()
    tl = land.get_editor_property("target_layers")
    names = [str(k) for k in tl.keys()]
    infos = [tl[k].get_editor_property("layer_info_obj") for k in tl.keys()]
    d = plan_dir() + "/"
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(
        land, 0, 0, 1197, 1197, d + "new_height.r16", infos, [d + "new_%s.r8" % n for n in names])
    print("landscape import", ok, names)
    assert ok


# actors that follow the ground: small props and dressing near the roads (never ruins, feet, POIs)
RESEAT_PREFIX = ("DET", "FURN", "AMB", "CMT", "RT_", "SPOI", "RES", "Resource", "BFD", "BGD",
                 "BER_HeapCover", "BER_Cover", "BER_Tree", "BER_PileupWreck", "BER_Power", "BER_Wreck",
                 "BER_StreetWreck", "BER_AlexBus", "BER_Log", "BER_Pole", "BER_Hedgehog")


def dump_movers():
    """once per map, before the first apply_moves (the recorded z is the pre-road ground seat)"""
    prev = {}
    if os.path.exists(plan_dir() + "/movers.json"):
        prev = {m[0]: m for m in json.load(open(plan_dir() + "/movers.json"))}
    plan = load_plan()
    i0, j0, i1, j1 = plan["delta_bbox"]
    x0, x1 = -59850 + i0 * 100 - 200, -59850 + i1 * 100 + 200
    y0, y1 = -59850 + j0 * 100 - 200, -59850 + j1 * 100 + 200
    out = []
    for a in _sub().get_all_level_actors():
        lab = a.get_actor_label()
        if not lab.startswith(RESEAT_PREFIX):
            continue
        p = a.get_actor_location()
        if lab in prev:
            out.append(prev[lab])                 # keep the pre-road seat recorded by an earlier run
        elif x0 <= p.x <= x1 and y0 <= p.y <= y1:
            out.append([lab, p.x, p.y, p.z])
    json.dump(out, open(plan_dir() + "/movers.json", "w"))
    print("movers", len(out))


def apply_moves():
    moves = json.load(open(plan_dir() + "/moves.json"))
    orig = {m[0]: m[3] for m in json.load(open(plan_dir() + "/movers.json"))}
    acts = _by_label(RESEAT_PREFIX)
    n = 0
    for lab, z0 in orig.items():
        a = acts.get(lab)
        if a is None:
            continue
        p = a.get_actor_location()
        a.set_actor_location(unreal.Vector(p.x, p.y, z0 + moves.get(lab, 0.0)), False, False)
        n += 1
    print("moved", n)


def save_map():
    ok = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    print("saved", ok)
