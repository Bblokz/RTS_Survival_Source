"""SK_Domruine clock tower (design C, owner pick 2026-12-09): import the meshes of gen_dom_clocktower.py and build
BP_DOM_ClockTower on the C++ ABellTower (Source/RTS_Survival/Environment/BellTower). Nothing is placed in a map.

Run in a throwaway editor that has the ABellTower class (ct_editor_server.py + ct_cmd.py, any map but SK_Domruine):
    g = {}; exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/clocktower/dom_clocktower_build.py").read(), g)
    print(g["run"]())                  # materials, attenuation, meshes (missing ones), Blueprint, verify
    print(g["run"](replace=True))      # import every mesh again over its asset
    print(g["verify"]())               # read-only

Mesh source: BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/gen_dom_clocktower.py -> clocktower_out/*.fbx,
dom_clocktower_kit.json (copied next to this folder's parent). Component names, pivots and placements come from the
kit json ("components").

Bell timing (Church_Bells, 27 s): onsets on a 0.84 s grid from 0.06 s, repeating every 3.35 s, the last full strike
near 21.3 s. Two bells, each striking at both ends of a 3.35 s swing, a quarter period apart, cover the grid.
"""
import json

import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/"
KIT_COPY = "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_clocktower_kit.json"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/ClockTower"
BP_NAME = "BP_DOM_ClockTower"
RUIN_KIT = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/"
RITUAL = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Ritual/"
SOUND = "/Game/RTS_Survival/Sounds/Ambience/Horror/Church_Bells"
SET_DIR = "/Game/RTS_Survival/Sounds/Settings/Ambience"
ATT_PATH = SET_DIR + "/Att_DOM_ClockTower_Bells"
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
HOLES_MI = RUIN_KIT + "Materials/MI_BerlinRuin_Wall_Holes"
DEBRIS = [RUIN_KIT + "Debris/SM_BerlinRuin_Debris_%d" % i for i in range(6)]
WALL_CPD = (1.0, 0.9, 0.8, 0.7)     # dom_map_build.WALL_CPD, the tint of the Dom kit walls

# slot name -> material asset
SLOT_MATS = {
    "M_BerlinRuin_Wall": RUIN_KIT + "Materials/MI_BerlinRuin_Wall",
    "M_BerlinRuin_Rubble": RUIN_KIT + "Materials/MI_BerlinRuin_Rubble",
    "Stone": RITUAL + "M_DomRitual_Stone", "Iron": RITUAL + "M_DomRitual_Iron", "CharWood": RITUAL + "M_DomRitual_CharWood",
    "Wax": RITUAL + "M_DomRitual_Wax", "Flame": RITUAL + "M_DomRitual_Flame",
    "Bronze": HOME + "/MI_DOM_ClockTower_Bronze", "Rust": HOME + "/MI_DOM_ClockTower_Rust",
    "Dial": HOME + "/MI_DOM_ClockTower_Dial",
}
# new instances of M_DomRitual_Iron: colour A, colour B (world noise blends them), roughness, metallic
NEW_MI = {
    "Bronze": ((0.11, 0.075, 0.035), (0.05, 0.10, 0.075), 0.5, 0.55),   # dark bronze with verdigris patches
    "Rust": ((0.10, 0.045, 0.022), (0.05, 0.035, 0.03), 0.85, 0.2),
    "Dial": ((0.40, 0.38, 0.32), (0.22, 0.20, 0.17), 0.7, 0.0),         # grimy enamel, not white at night
}
# Natural Sound, linear in dB over the falloff: full to 40 m from the ear, -30 dB at 180 m (the wind breach: 12 / 45 m).
ATT = dict(inner=4000.0, falloff=14000.0, db_at_max=-30.0, lpf_min=6000.0, lpf_max=16000.0, lpf_hz_far=3000.0,
           stereo_spread=800.0, non_spatial_start=2500.0, non_spatial_end=900.0)
HEALTH = 16000.0
HOLE = dict(radius_per_mm=0.8, max_radius=110.0, min_radius=12.0, area_per_piece=5000.0, max_pieces=3,
            max_hidden_share=0.25)
STAGES = [(0.75, "ClockTowerStage1"), (0.5, "ClockTowerStage2"), (0.25, "ClockTowerStage3")]
STAGE_OF = {"DropCornerNW": 1, "DropCross": 1, "DropCornerNE": 2, "DropSpire": 2, "DropBlockW": 3, "DialE": 3}
SWING_PERIOD = 3.35
FIRST_STRIKE = 0.06
BELLS = [("BellL", 70.0, FIRST_STRIKE), ("BellM", 75.0, FIRST_STRIKE + SWING_PERIOD / 4.0)]
HANDS = [("HourE", 0.5), ("MinuteE", 6.0), ("HourW", 0.5), ("MinuteW", 6.0)]      # + = clockwise seen from outside
AIM_POINTS = [(340, 0, 600), (340, -250, 1500), (340, 250, 2300), (0, -430, 1900), (0, 430, 1900), (-430, 0, 450)]
NAV_BOXES = [  # name, centre, half extent (cm): footprint + buttresses, shore runs and pads; north-south symmetric
    ("NavBlock_Tower", (0, 0, 300), (520, 640, 400)),
    ("NavBlock_ShoreW", (0, -940, 150), (200, 330, 200)),
    ("NavBlock_ShoreE", (0, 940, 150), (200, 330, 200)),
]

EAL = unreal.EditorAssetLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary
BEL = unreal.BlueprintEditorLibrary
MEL = unreal.MaterialEditingLibrary


def load_kit():
    try:
        return json.load(open(SRC + "dom_clocktower_kit.json"))
    except (PermissionError, OSError):
        return json.load(open(KIT_COPY))


def save(asset):
    return EAL.save_loaded_asset(asset, False)


# ---------------------------------------------------------------- materials and sound
def step_materials():
    log = []
    parent = unreal.load_asset(RITUAL + "M_DomRitual_Iron")
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for slot, (ca, cb, rough, metal) in NEW_MI.items():
        path = SLOT_MATS[slot]
        if EAL.does_asset_exist(path):
            mi = unreal.load_asset(path)
        else:
            mi = tools.create_asset(path.split("/")[-1], HOME, unreal.MaterialInstanceConstant,
                                    unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", parent)
        MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(ca[0], ca[1], ca[2], 1.0))
        MEL.set_material_instance_vector_parameter_value(mi, "ColorVariation", unreal.LinearColor(cb[0], cb[1], cb[2], 1.0))
        MEL.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
        MEL.set_material_instance_scalar_parameter_value(mi, "Metallic", metal)
        MEL.update_material_instance(mi)
        log.append("%s saved=%s" % (path, save(mi)))
    return log


def step_attenuation():
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if not EAL.does_asset_exist(ATT_PATH):
        tools.create_asset(ATT_PATH.split("/")[-1], SET_DIR, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    a = unreal.load_asset(ATT_PATH)
    s = a.get_editor_property("attenuation")
    failed = []
    for k, v in (("attenuate", True), ("spatialize", True),
                 ("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND),
                 ("attenuation_shape", unreal.AttenuationShape.SPHERE),
                 ("attenuation_shape_extents", unreal.Vector(ATT["inner"], 0.0, 0.0)),
                 ("falloff_distance", ATT["falloff"]), ("d_b_attenuation_at_max", ATT["db_at_max"]),
                 ("attenuate_with_lpf", True), ("lpf_radius_min", ATT["lpf_min"]), ("lpf_radius_max", ATT["lpf_max"]),
                 ("lpf_frequency_at_min", 20000.0), ("lpf_frequency_at_max", ATT["lpf_hz_far"]),
                 ("stereo_spread", ATT["stereo_spread"]),
                 ("non_spatialized_radius_start", ATT["non_spatial_start"]),
                 ("non_spatialized_radius_end", ATT["non_spatial_end"]),
                 ("enable_listener_focus", False), ("enable_occlusion", False), ("enable_reverb_send", False)):
        try:
            s.set_editor_property(k, v)
        except Exception as e:  # noqa: BLE001 - report and keep going
            failed.append("%s: %s" % (k, e))
    a.set_editor_property("attenuation", s)
    out = ["%s saved=%s failed=%s" % (ATT_PATH, save(a), failed or "none")]
    wave = unreal.load_asset(SOUND)
    cls = wave.get_editor_property("sound_class_object")
    out.append("Church_Bells %.2f s, class %s (left as it is)" % (wave.get_editor_property("duration"),
                                                                  cls.get_name() if cls else "None"))
    return out


# ---------------------------------------------------------------- meshes
def step_import(replace=False):
    kit = load_kit()
    names = list(kit["meshes"])
    todo = [n for n in names if replace or not EAL.does_asset_exist(HOME + "/" + n)]
    log = ["import %d of %d meshes" % (len(todo), len(names))]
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
            task.filename = SRC + "clocktower_out/" + name + ".fbx"
            task.destination_path = HOME
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = True
            task.options = ui
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name in todo:
        mesh = unreal.load_asset(HOME + "/" + name)
        if mesh is None:
            log.append(name + ": NOT IMPORTED")
            continue
        slots = kit["meshes"][name]["slots"]
        static = mesh.get_editor_property("static_materials")
        for i, sm in enumerate(static):
            slot = str(sm.get_editor_property("material_slot_name"))
            if slot not in SLOT_MATS and i < len(slots):
                slot = slots[i]
            mat = unreal.load_asset(SLOT_MATS[slot]) if slot in SLOT_MATS else None
            if mat is None:
                log.append("%s slot %d %s: no material" % (name, i, slot))
                continue
            mesh.set_material(i, mat)
        mesh.set_editor_property("light_map_coordinate_index", 1)
        mesh.set_editor_property("light_map_resolution", 128 if name.endswith(("Shell", "Interior")) else 32)
        log.append("%s imported (%d slots), saved=%s" % (name, len(static), save(mesh)))
    return log


# ---------------------------------------------------------------- Blueprint
def _named(bp):
    out = {}
    for handle in list(SDS.k2_gather_subobject_data_for_blueprint(bp)):
        data = SDL.get_data(handle)
        template = SDL.get_object(data)
        if template is None or isinstance(template, unreal.Actor):
            out.setdefault("__actor__", (handle, template))
            continue
        name = str(SDL.get_variable_name(data))
        out[name] = (handle, template)
        if isinstance(template, unreal.SceneComponent) and SDL.is_root_component(data):
            out["__root__"] = (handle, template)
    if "__root__" not in out and isinstance(out.get("DefaultSceneRoot", (None, None))[1], unreal.SceneComponent):
        out["__root__"] = out["DefaultSceneRoot"]
    return out


def _add(bp, parent_handle, cls, name):
    params = unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=cls, blueprint_context=bp)
    handle, fail = SDS.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError("%s: adding %s failed: %s" % (bp.get_name(), name, fail))
    SDS.rename_subobject(handle, unreal.Text(name))
    return handle


def _blueprint():
    path = HOME + "/" + BP_NAME
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path), False
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.BellTower)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(BP_NAME, HOME, unreal.Blueprint, factory)
    if bp is None:
        raise RuntimeError("could not create " + path)
    return bp, True


def _ruin_collision(comp):
    """The Dom kit walls' collision: stops shells, weapon traces and clicks; ignores pawns and the camera."""
    ch, rs = unreal.CollisionChannel, unreal.CollisionResponseType
    comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    comp.set_collision_object_type(ch.ECC_DESTRUCTIBLE)
    comp.set_collision_response_to_all_channels(rs.ECR_IGNORE)
    comp.set_collision_response_to_channel(ch.ECC_BUILDING_PLACEMENT, rs.ECR_OVERLAP)
    for blocked in (ch.ECC_VISIBILITY, ch.ECC_PROJECTILE, ch.ECC_ENEMY, ch.ECC_PLAYER):
        comp.set_collision_response_to_channel(blocked, rs.ECR_BLOCK)


def _mesh_template(comp, mesh, loc, rot, collide, tag=None):
    comp.set_editor_property("static_mesh", mesh)
    comp.set_editor_property("override_materials", [])
    comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    comp.set_editor_property("relative_location", unreal.Vector(*loc))
    comp.set_editor_property("relative_rotation", rot)
    comp.set_editor_property("can_ever_affect_navigation", False)
    comp.set_editor_property("receives_decals", False)
    if collide:
        _ruin_collision(comp)
    else:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
    # drop pieces simulate physics later: the body must exist although they do not collide until then
    comp.set_editor_property("always_create_physics_state", tag is not None)
    comp.set_editor_property("component_tags", [tag] if tag else [])
    if mesh.get_name().endswith(("Shell", "Drop_CornerNW", "Drop_CornerNE", "Drop_BlockW", "Drop_Spire")):
        for index, value in enumerate(WALL_CPD):
            comp.set_default_custom_primitive_data_float(index, float(value))


def _holes_template(comp):
    comp.set_editor_property("WallMeshComponentName", "Shell")
    comp.set_editor_property("DamagedMaterials", [unreal.load_asset(HOLES_MI)])
    comp.set_editor_property("DebrisMeshes", [unreal.load_asset(p) for p in DEBRIS])
    hole = comp.get_editor_property("HoleSettings")
    hole.set_editor_property("hole_radius_per_calibre_mm", HOLE["radius_per_mm"])
    hole.set_editor_property("max_hole_radius", HOLE["max_radius"])
    hole.set_editor_property("max_hidden_share_while_alive", HOLE["max_hidden_share"])
    comp.set_editor_property("HoleSettings", hole)
    grid = comp.get_editor_property("GridSettings")
    grid.set_editor_property("grid_axis", unreal.WallHoleGridAxis.NO_GRID)
    grid.set_editor_property("hole_centre_outset_share", 0.0)
    grid.set_editor_property("min_hole_radius", HOLE["min_radius"])
    grid.set_editor_property("area_per_debris_piece", HOLE["area_per_piece"])
    grid.set_editor_property("max_pieces_per_hit", HOLE["max_pieces"])
    comp.set_editor_property("GridSettings", grid)
    collapse = comp.get_editor_property("CollapseSettings")
    collapse.set_editor_property("collapse_into_chunks_on_death", False)
    comp.set_editor_property("CollapseSettings", collapse)


def _nav_box(comp, centre, half):
    comp.set_editor_property("relative_location", unreal.Vector(*centre))
    comp.set_editor_property("box_extent", unreal.Vector(*half))
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("generate_overlap_events", False)
    comp.set_editor_property("can_ever_affect_navigation", True)
    comp.set_editor_property("dynamic_obstacle", True)
    comp.set_editor_property("area_class_override", unreal.NavArea_Null)
    comp.set_editor_property("use_system_default_obstacle_area_class", False)
    comp.set_editor_property("hidden_in_game", True)


def _hand_rotation(angle):
    return unreal.MathLibrary.rotator_from_axis_and_angle(unreal.Vector(0.0, 1.0, 0.0), angle)


def step_blueprint():
    kit = load_kit()
    comps = kit["components"]
    bp, created = _blueprint()
    named = _named(bp)
    if "__root__" not in named:
        _add(bp, named["__actor__"][0], unreal.SceneComponent, "DefaultSceneRoot")
        named = _named(bp)
    root_handle, root = named["__root__"]
    root.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    # parents first (hands hang on their dials)
    order = sorted(comps, key=lambda k: len(comps[k]) > 3)
    for key in order:
        entry = comps[key]
        if key not in named:
            parent = named[entry[3]][0] if len(entry) > 3 else root_handle
            _add(bp, parent, unreal.StaticMeshComponent, key)
            named = _named(bp)
    for key, centre, half in NAV_BOXES:
        if key not in named:
            _add(bp, root_handle, unreal.BoxComponent, key)
    if "WallHoleDamage" not in named:
        _add(bp, named["__actor__"][0], unreal.WallHoleDamageComponent, "WallHoleDamage")
    for i in range(2):
        if "CandleLight%d" % i not in named:
            _add(bp, root_handle, unreal.PointLightComponent, "CandleLight%d" % i)
    named = _named(bp)
    for key, entry in comps.items():
        mesh = unreal.load_asset(HOME + "/" + entry[0])
        if mesh is None:
            raise RuntimeError(entry[0] + " is not imported")
        rot = _hand_rotation(entry[4]) if len(entry) > 3 else unreal.Rotator(0.0, 0.0, float(entry[2]))
        stage = STAGE_OF.get(key)
        _mesh_template(named[key][1], mesh, entry[1], rot, collide=(key == "Shell"),
                       tag=STAGES[stage - 1][1] if stage else None)
    for key, centre, half in NAV_BOXES:
        _nav_box(named[key][1], centre, half)
    _holes_template(named["WallHoleDamage"][1])
    lights = kit["meshes"]["SM_DOM_ClockTower_Interior"].get("lights_cm", [])
    for i in range(2):
        light = named["CandleLight%d" % i][1]
        light.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        if i < len(lights):
            light.set_editor_property("relative_location", unreal.Vector(*lights[i]))
        light.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        light.set_editor_property("intensity", 60.0)
        light.set_editor_property("light_color", unreal.Color(255, 150, 70, 255))
        light.set_editor_property("attenuation_radius", 650.0)
        light.set_editor_property("cast_shadows", False)
        light.set_editor_property("source_radius", 30.0)
    BEL.compile_blueprint(bp)
    _class_defaults(bp)
    BEL.compile_blueprint(bp)
    return "%s %s, saved=%s" % (BP_NAME, "created" if created else "updated", save(bp))


def _class_defaults(bp):
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("MaxHealth", HEALTH)
    cdo.set_editor_property("HealthFloorShare", 0.25)
    cdo.set_editor_property("health", HEALTH)
    cdo.set_editor_property("damage_reduction", 0.0)
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(*p) for p in AIM_POINTS])
    stages = []
    for share, tag in STAGES:
        st = unreal.BellTowerDamageStage()
        st.set_editor_property("HealthShare", share)
        st.set_editor_property("ComponentTag", tag)
        stages.append(st)
    cdo.set_editor_property("DamageStages", stages)
    ring = cdo.get_editor_property("RingSettings")
    ring.set_editor_property("Sound", unreal.load_asset(SOUND))
    ring.set_editor_property("Attenuation", unreal.load_asset(ATT_PATH))
    ring.set_editor_property("SwingPeriodSeconds", SWING_PERIOD)
    ring.set_editor_property("PreRollSeconds", SWING_PERIOD)
    ring.set_editor_property("LastStrikeSeconds", 21.3)
    ring.set_editor_property("RingOutSeconds", 5.0)
    ring.set_editor_property("SoundOffset", unreal.Vector(0.0, 0.0, 2900.0))
    cdo.set_editor_property("RingSettings", ring)
    bells = []
    for name, amp, first in BELLS:
        b = unreal.BellTowerBell()
        b.set_editor_property("ComponentName", name)
        b.set_editor_property("SwingAmplitudeDegrees", amp)
        b.set_editor_property("FirstStrikeSeconds", first)
        bells.append(b)
    cdo.set_editor_property("Bells", bells)
    hands = []
    for name, deg in HANDS:
        h = unreal.BellTowerClockHand()
        h.set_editor_property("ComponentName", name)
        h.set_editor_property("DegreesPerRing", deg)
        hands.append(h)
    cdo.set_editor_property("ClockHands", hands)


# ---------------------------------------------------------------- verify
def verify():
    kit = load_kit()
    bad, lines = [], []
    for name, want in kit["meshes"].items():
        mesh = unreal.load_asset(HOME + "/" + name) if EAL.does_asset_exist(HOME + "/" + name) else None
        if mesh is None:
            bad.append(name + ": missing")
            continue
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        box = mesh.get_bounding_box()
        err = max(abs(box.min.x - want["min_cm"][0]), abs(box.max.x - want["max_cm"][0]),
                  abs(box.min.y - want["min_cm"][1]), abs(box.max.y - want["max_cm"][1]),
                  abs(box.min.z - want["min_cm"][2]), abs(box.max.z - want["max_cm"][2]))
        mats = [mesh.get_material(i).get_name() if mesh.get_material(i) else "None"
                for i in range(len(mesh.get_editor_property("static_materials")))]
        if err > 3.0 or hulls != want["hulls"] or "None" in mats:
            bad.append("%s: bounds err %.1f, hulls %d/%d, materials %s" % (name, err, hulls, want["hulls"], mats))
        lines.append("%s tris %d hulls %d bounds err %.1f" % (name, mesh.get_num_triangles(0), hulls, err))
    bp = unreal.load_asset(HOME + "/" + BP_NAME) if EAL.does_asset_exist(HOME + "/" + BP_NAME) else None
    if bp is None:
        bad.append(BP_NAME + ": missing")
    else:
        cdo = unreal.get_default_object(bp.generated_class())
        named = _named(bp)
        want = set(kit["components"]) | {n for n, _, _ in NAV_BOXES} | {"WallHoleDamage", "CandleLight0", "CandleLight1"}
        missing = sorted(want - set(named))
        if missing:
            bad.append("components missing: %s" % missing)
        tags = {k: list(named[k][1].get_editor_property("component_tags")) for k in STAGE_OF if k in named}
        lines.append("BP health %.0f floor %.2f stages %d bells %d hands %d tags %s" % (
            cdo.get_editor_property("MaxHealth"), cdo.get_editor_property("HealthFloorShare"),
            len(cdo.get_editor_property("DamageStages")), len(cdo.get_editor_property("Bells")),
            len(cdo.get_editor_property("ClockHands")), tags))
        ring = cdo.get_editor_property("RingSettings")
        if ring.get_editor_property("Sound") is None or ring.get_editor_property("Attenuation") is None:
            bad.append("ring sound / attenuation not set")
    return "\n".join(lines + ["PROBLEMS: %s" % (bad or "none")])


def run(replace=False):
    log = []
    log += step_materials()
    log += step_attenuation()
    log += step_import(replace)
    log.append(step_blueprint())
    return "\n".join(log + [verify()])
