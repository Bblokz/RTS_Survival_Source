"""In-editor build of SK_Kursk, the 2v2 Kursk steppe skirmish map (2026-12-22). Runs in a throwaway editor
(ku_editor_nullrhi.sh / ku_editor_gpu.sh) driven by ku_editor_server.py + ku_cmd.py:

    import importlib, sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import ku_map_build as G; importlib.reload(G)
    G.step_base()                              # once: template copy, strip, landscape, level actors, light
    G.step_rebuild(landscape=True)             # after every ku_terrain_gen.py run
    _defer = G.W.rebuild_nav_and_save()

Design: MapDesigner/Skirmish/Kursk. Every actor has the KU_ label prefix, outliner folder Kursk/. Generic steps come from
wismut_map_build (retargeted globals), helpers from wr_map_build's pattern."""
import importlib
import json
import math
import re
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/EnemyItemMaps")
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
import wismut_map_build as W  # noqa: E402

importlib.reload(W)

SAVED = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/"
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Kursk"
DATA = MAP_PATH + "/"                      # owner rule: the map's data assets in a folder named like the map
PREFIX, FOLDER = "KU_", "Kursk/"
LS = "/Game/RTS_Survival/Materials/ground/Landscape/Kursk/"
LAYERS = ("KU_DeadSteppe", "KU_Chernozem", "KU_Stubble", "KU_Chalk", "KU_WetMud", "KU_Ash")
W.MAP_PATH = MAP_PATH
W.LAYOUT_FILE = SAVED + "terrain/KU_layout.json"
W.SHOTS = SAVED + "shots/"
W.LANDSCAPE_LABEL = PREFIX + "Landscape"
W.LANDSCAPE_MATERIAL = LS + "MI_LS_Kursk"
W.LAYER_INFOS = {name: LS + "DATA/%s_LayerInfo" % name for name in LAYERS}
W.PREFIX, W.FOLDER = PREFIX, FOLDER
W.Z_LOW, W.Z_HIGH = -600.0, 3400.0
W.NAV_LOW, W.NAV_HIGH = -500.0, 2400.0
W.LAYOUT = {}
W.HEIGHTS = None
AI_PLAYER = 2
AI_BP = DATA + "BP_KU_SkirmishAI"
WATER_MI = DATA + "MI_KU_StreamWater2"
PATH_ROOT = "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/"
TRENCH_BP = "/Game/RTS_Survival/Blueprints/Environment/Trenches/SteppeFieldTrench/BP_SteppeFieldTrenchSpline"
DRESS_FILE = SAVED + "terrain/KU_dress.json"
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary


def log(text):
    W.log("KU " + str(text))
    print(text)


def L():
    if not W.LAYOUT:
        W.load_layout()
    return W.LAYOUT


def dress():
    return json.load(open(DRESS_FILE))


def gz(x, y):
    L()
    return W.ground_z(x, y)


def sub():
    return W.actors_sub()


_ASSETS = {}


def asset(path):
    if path not in _ASSETS:
        _ASSETS[path] = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
    return _ASSETS[path]


def spawn(path, label, x, y, z, yaw=0.0, folder="", pitch=0.0, roll=0.0, scale=None):
    """Spawn from the asset: spawning by class divides by zero in a -nullrhi editor (no viewport placement)."""
    obj = asset(path)
    if obj is None:
        raise RuntimeError("missing " + path)
    actor = sub().spawn_actor_from_object(obj, unreal.Vector(x, y, z), unreal.Rotator(roll, pitch, yaw))
    actor.set_actor_label(PREFIX + label)
    actor.set_folder_path(FOLDER + folder)
    if scale and scale != 1.0:
        s = scale if isinstance(scale, (list, tuple)) else (scale, scale, scale)
        actor.set_actor_scale3d(unreal.Vector(*s))
    return actor


def add_component(actor, cls, parent=None):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(actor)[0]
    handle, _ = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent or root, new_class=cls))
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    return lib.get_object(lib.get_data(handle)), handle


def child_mi(path, parent, scalars=None, vectors=None):
    mi = asset(path)
    if mi is None:
        folder, name = path.rsplit("/", 1)
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.MaterialInstanceConstant,
                                                                      unreal.MaterialInstanceConstantFactoryNew())
        _ASSETS[path] = mi
    MEL.set_material_instance_parent(mi, unreal.load_asset(parent))
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi, False)
    return mi


# ---- base -------------------------------------------------------------------------------------------------------
def no_baked_collision():
    """bBakeMaterialPositionOffsetIntoCollision renders grass maps on every save (GPU): off, so -nullrhi saves work."""
    for actor in W.all_actors():
        if isinstance(actor, unreal.LandscapeProxy):
            actor.set_editor_property("bake_material_position_offset_into_collision", False)


def step_duplicate():
    if not EAL.does_asset_exist(MAP_PATH):
        unreal.EditorLoadingAndSavingUtils.load_map(W.TEMPLATE_MAP)
        no_baked_collision()
        log("template saved as %s: %s" % (MAP_PATH, unreal.EditorLoadingAndSavingUtils.save_map(W.world(), MAP_PATH)))
    unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
    no_baked_collision()
    W.require_map()


def step_player_start():
    x, y = L()["starts"]["hq_1"]
    for actor in W.all_actors():
        if isinstance(actor, unreal.PlayerStart) or actor.get_class().get_name().lower() == "rts_playerstart_c":
            actor.set_actor_location(unreal.Vector(x, y, gz(x, y) + 100.0), False, False)
            actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)


def step_base():
    L()
    step_duplicate()
    W.step_strip()
    W.step_landscape()
    no_baked_collision()
    W.step_fit_level_actors()
    step_player_start()
    log("base done")


# ---- gameplay ---------------------------------------------------------------------------------------------------
def step_controller():
    """One placed skirmish AI: the match subsystem takes its class from the definition and spawns one per AI player."""
    W.require_map()
    if not EAL.does_asset_exist(AI_BP):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.SkirmishEnemyController)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(AI_BP.rsplit("/", 1)[1], DATA.rstrip("/"), None, factory)
        EAL.save_loaded_asset(bp, False)
    for actor in W.all_actors():
        if actor.get_class().get_name() in ("RTS_BP_EnemyController_C", "SkirmishEnemyController", "BP_KU_SkirmishAI_C"):
            sub().destroy_actor(actor)
    x, y = L()["starts"]["hq_3"]
    ai = spawn(AI_BP, "SkirmishAI_North", x, y, gz(x, y) + 50.0, 180.0, "Players")
    ai.set_editor_property("controlled_player", AI_PLAYER)
    ai.set_editor_property("personality", unreal.SkirmishPersonality.BALANCED)
    ai.set_editor_property("build_focus", unreal.SkirmishBuildFocus.NORMAL)


def step_gameplay():
    W.require_map()
    step_player_start()
    step_controller()
    W.clear_prefix(PREFIX + "Res_")
    W.clear_prefix(PREFIX + "Cap_")
    missing = set()
    for n in L()["nodes"]:
        if asset(n["bp"]) is None:
            missing.add(n["bp"])
            continue
        spawn(n["bp"], "Res_" + n["label"], n["x"], n["y"], gz(n["x"], n["y"]), n["yaw"], "Resources/" + n["kind"])
    for c in L()["captures"]:
        a = spawn(c["bp"], "Cap_" + c["label"], c["x"], c["y"], gz(c["x"], c["y"]), c["yaw"], "SupplyPoints")
        s = a.get_editor_property("supply_point_settings")
        s.set_editor_property("initial_owning_player", 0)                      # neutral: neither team starts with it
        a.set_editor_property("supply_point_settings", s)
    log("gameplay: %d nodes, %d supply points, missing %s" % (len(L()["nodes"]), len(L()["captures"]), sorted(missing) or "none"))


def step_mission():
    """Owner's pick 2026-12-22: the same start as SK_Domruine (its amounts are copied, never typed here) and a faint view of
    unexplored ground. Without amounts a new player's packaged game starts on whatever cards the profile holds: maybe nothing."""
    W.require_map()
    source = unreal.load_asset("/Game/RTS_Survival/Maps/Skirmish/SK_Domruine")
    theirs = [a for a in unreal.GameplayStatics.get_all_actors_of_class(source, unreal.MissionManager)] if source else []
    if len(theirs) != 1:
        raise RuntimeError("SK_Domruine has %d mission managers" % len(theirs))
    mine = [a for a in W.all_actors() if isinstance(a, unreal.MissionManager)]
    if len(mine) != 1:
        raise RuntimeError("this map has %d mission managers" % len(mine))
    for name in ("M_MissionStartingResources", "bRevealUnexploredFog", "UnexploredFogReveal"):
        mine[0].set_editor_property(name, theirs[0].get_editor_property(name))
    mine[0].set_editor_property("UnexploredFogReveal", 0.15)       # owner's pick: brighter than Domruine's 0.1, the most it allows
    log("mission: %s, reveal %s %.3f" % (mine[0].get_editor_property("M_MissionStartingResources").export_text(),
                                        mine[0].get_editor_property("bRevealUnexploredFog"), mine[0].get_editor_property("UnexploredFogReveal")))


# ---- streams ----------------------------------------------------------------------------------------------------
def step_water():
    W.require_map()
    W.clear_prefix(PREFIX + "Water_")
    mi = unreal.load_asset(WATER_MI)                       # ku_water_build.py
    if mi is None:
        raise RuntimeError("run ku_water_build.py first: " + WATER_MI)
    for k, (x, y, lx, ly, yaw) in enumerate(dress()["water"]):
        a = spawn("/Engine/BasicShapes/Plane", "Water_%02d" % k, x, y, L()["water_z"], yaw, "Water", scale=[lx / 100.0, ly / 100.0, 1.0])
        c = a.static_mesh_component
        c.set_material(0, mi)
        c.set_collision_profile_name("NoCollision")
        c.set_editor_property("can_ever_affect_navigation", False)
        # a water sheet shades nothing
        for name in ("cast_shadow", "cast_dynamic_shadow", "cast_static_shadow", "affect_distance_field_lighting",
                     "affect_dynamic_indirect_lighting", "visible_in_ray_tracing", "receives_decals"):
            c.set_editor_property(name, False)
    log("water planes %d" % len(dress()["water"]))


def step_navboxes():
    W.require_map()
    W.clear_prefix(PREFIX + "NavBlock_")
    boxes = dress()["navboxes"]
    for start in range(0, len(boxes), 60):
        actor = sub().spawn_actor_from_class(unreal.Actor, unreal.Vector(0.0, 0.0, 0.0))
        actor.set_actor_label("%sNavBlock_%02d" % (PREFIX, start // 60))
        actor.set_folder_path(FOLDER + "Nav")
        root, handle = add_component(actor, unreal.SceneComponent)
        root.set_mobility(unreal.ComponentMobility.STATIC)
        for cx, cy, hx, hy, yaw, z0, z1 in boxes[start:start + 60]:
            comp, _ = add_component(actor, unreal.BoxComponent, handle)
            comp.set_mobility(unreal.ComponentMobility.STATIC)
            comp.set_editor_property("relative_location", unreal.Vector(cx, cy, (z0 + z1) * 0.5))
            comp.set_editor_property("relative_rotation", unreal.Rotator(0.0, 0.0, yaw))
            comp.set_editor_property("box_extent", unreal.Vector(hx, hy, (z1 - z0) * 0.5))
            comp.set_collision_profile_name("NoCollision")
            comp.set_editor_property("generate_overlap_events", False)
            comp.set_editor_property("can_ever_affect_navigation", True)
            comp.set_editor_property("dynamic_obstacle", True)
            comp.set_editor_property("area_class_override", unreal.NavArea_Null)
            comp.set_editor_property("use_system_default_obstacle_area_class", False)
            comp.set_editor_property("hidden_in_game", True)
    log("nav boxes %d" % len(boxes))


# ---- dressing ---------------------------------------------------------------------------------------------------
def set_spline(actor, points, lift):
    spline = actor.get_component_by_class(unreal.SplineComponent)
    spline.set_spline_points([unreal.Vector(x, y, gz(x, y) + lift) for x, y in points], unreal.SplineCoordinateSpace.WORLD, True)
    spline.set_editor_property("spline_has_been_edited", True)
    return spline


CRUSH_CUES = "/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_"
# plants on this map (all crop-field actors) -> the map's own crush cue; the shared Blueprints play a bullet-hit-grass cue
CRUSH_CUE_OF = {"BP_CropField_Wheat": "Wheat", "BP_CropField_WheatBurned": "DryGrass", "BP_CrushableScrub_DryGrass": "DryGrass",
                "BP_CrushableScrub_Thistle": "DryGrass", "BP_CrushableScrub_DeadBrush": "DryGrass",
                "BP_KU_Veg_Sunflowers": "Stalks", "BP_KU_Veg_ThistleThicket": "Stalks", "BP_KU_Veg_Reeds": "Reeds", "BP_KU_Veg_Blackthorn": "Twigs", "BP_KU_Veg_Burdock": "Leaves",
                "BP_KU_Veg_Tumbleweed": "Tumbleweed", "BP_KU_Veg_Wormwood": "DryGrass", "BP_KU_Veg_TallGrass": "DryGrass"}


def bleach_wheat(actor, bp):
    """The farm maps' wheat is ripe gold; here it died standing: grey straw. Own instance, the shared one is left alone."""
    if not bp.endswith("BP_CropField_Wheat"):
        return
    mel, parent = unreal.MaterialEditingLibrary, unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/Materials/MI_FarmCrops")
    tints = {}
    for name, (r, g, b) in {"InstanceTintLow": (0.36, 0.36, 0.36), "InstanceTintHigh": (0.47, 0.46, 0.44), "FieldPatchTint": (0.60, 0.58, 0.56)}.items():
        v = mel.get_material_instance_vector_parameter_value(parent, name)
        tints[name] = (v.r * r, v.g * g, v.b * b, v.a)
    actor.set_editor_property("material_override", child_mi(DATA + "MI_KU_DeadWheat", parent.get_path_name().split(".")[0], vectors=tints))


def set_crush_sound(actor, bp):
    """Per instance, so no shared Blueprint changes. The cue has no attenuation of its own: it must come with these two."""
    group = CRUSH_CUE_OF.get(bp.rsplit("/", 1)[1])
    if group is None:
        return
    fx = actor.get_editor_property("CrushFX")
    text = fx.export_text()                                                # the struct's fields are EditDefaultsOnly: only text gets in
    settings = "/Game/RTS_Survival/Sounds/Settings/Collapse/"
    for field, path, cls in (("CollapseSfx", CRUSH_CUES + group, "/Script/Engine.SoundCue"),
                             ("SfxAttenuation", settings + "Att_Collapse", "/Script/Engine.SoundAttenuation"),
                             ("SfxConcurrency", settings + "SC_Collapse", "/Script/Engine.SoundConcurrency")):
        value = "%s=\"%s'%s.%s'\"" % (field, cls, path, path.rsplit("/", 1)[1])
        text, n = re.subn(r'%s=(None|"[^"]*"|[^,()"]+)' % field, lambda _m: value, text)
        if n == 0:                                                         # a None field is not exported
            text = text.rstrip()[:-1] + "," + value + ")"
    fx.import_text(text)
    actor.set_editor_property("CrushFX", fx)
    got = actor.get_editor_property("CrushFX")
    if got.collapse_sfx is None or got.collapse_sfx.get_name() != "Cue_KU_Crush_" + group or got.sfx_attenuation is None:
        raise RuntimeError("crush sound did not stick on %s: %s" % (bp, got.collapse_sfx))


def grey_paths():
    """The shared footpath and junction decals are mustard yellow on this grey steppe: own copies, less colour, fainter."""
    for name, parent, opacity in (("Footpath", "MI_GroundPath_Footpath", 0.62), ("RutJunction", "Decals/MI_PathDecal_RutJunction", 0.60),
                                  ("DustSpill", "Decals/MI_PathDecal_DustSpill", 0.50)):
        src = unreal.load_asset(PATH_ROOT + parent)
        t = MEL.get_material_instance_vector_parameter_value(src, "Tint")
        o = MEL.get_material_instance_scalar_parameter_value(src, "Opacity")
        child_mi(DATA + "MI_KU_" + name, PATH_ROOT + parent, {"Opacity": o * opacity}, {"Tint": (t.r * 0.70, t.g * 0.76, t.b * 0.95, t.a)})


def step_splines():
    """Roads, tracks, fences, crop fields and trenches: spawned from their Blueprints, points from the dress file."""
    W.require_map()
    W.clear_prefix(PREFIX + "Spl_")
    count = {}
    grey_paths()
    for letter, opacity in (("A", 0.72), ("B", 0.46), ("C", 0.22)):            # ku_dress.TAILS
        child_mi(DATA + "MI_KU_TrackFade_" + letter, "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/MI_GroundPath_TwoTrack", {"Opacity": opacity})
    for sp in dress()["splines"]:
        x, y = sp["pts"][0]
        if sp["kind"] == "field":                                               # closed outline in the field's own axes
            cx, cy = sp["at"]
            a = spawn(sp["bp"], "Spl_" + sp["id"], cx, cy, gz(cx, cy) + 50.0, sp["yaw"], sp["folder"])
            c, s = math.cos(math.radians(sp["yaw"])), math.sin(math.radians(sp["yaw"]))
            outline = a.get_component_by_class(unreal.SplineComponent)
            outline.set_spline_points([unreal.Vector((px - cx) * c + (py - cy) * s, (py - cy) * c - (px - cx) * s, 0.0) for px, py in sp["pts"]],
                                      unreal.SplineCoordinateSpace.LOCAL, True)
            outline.set_editor_property("spline_has_been_edited", True)
            bleach_wheat(a, sp["bp"])
            a.set_actor_location(unreal.Vector(cx, cy, gz(cx, cy) + 51.0), False, False)         # reruns the construction script
            set_crush_sound(a, sp["bp"])
            count["field"] = count.get("field", 0) + 1
            continue
        lift = 0.0 if sp["kind"] in ("trench", "fence") else 150.0             # only the ground paths snap down; a lifted fence floats
        a = spawn(sp["bp"], "Spl_" + sp["id"], x, y, gz(x, y) + lift, 0.0, sp["folder"])
        if sp["kind"] == "trench":
            spline = a.get_editor_property("TrenchPath")
            spline.set_spline_points([unreal.Vector(px, py, gz(px, py)) for px, py in sp["pts"]], unreal.SplineCoordinateSpace.WORLD, True)
            spline.set_editor_property("spline_has_been_edited", True)
            a.call_method("SnapSplinePointsToGround")
            pieces = a.get_editor_property("PieceCount")
            if not pieces:
                log("trench %s laid NO pieces" % sp["id"])
        else:
            set_spline(a, sp["pts"], lift)
            if sp.get("mi"):
                a.set_editor_property("PathMaterial", unreal.load_asset(sp["mi"] if sp["mi"].startswith("/Game") else PATH_ROOT + sp["mi"]))
            if sp.get("width"):                                                 # nudged so the construction script reruns
                a.set_editor_property("PathWidth", sp["width"] + 1.0)
                a.set_editor_property("PathWidth", sp["width"])
        count[sp["kind"]] = count.get(sp["kind"], 0) + 1
    log("splines %s" % count)


def pole_wood():
    """Grey, weathered timber for the power poles: their own material is painted blue."""
    path = DATA + "M_KU_PoleWood"
    if asset(path) is None:
        src = "/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT1/OpelBlitz_Barracks/TempTentBarracks/Wood026_2K_Color"
        folder, name = path.rsplit("/", 1)
        m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
        tex = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSample, -700, 0)
        tex.set_editor_property("texture", unreal.load_asset(src))
        grey = MEL.create_material_expression(m, unreal.MaterialExpressionDesaturation, -450, 0)
        amount = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -700, 260)
        amount.set_editor_property("r", 0.45)
        tint = MEL.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -450, 200)
        tint.set_editor_property("constant", unreal.LinearColor(0.30, 0.27, 0.24, 1.0))
        mul = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, -220, 0)
        rough = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -220, 260)
        rough.set_editor_property("r", 0.92)
        ok = [MEL.connect_material_expressions(tex, "RGB", grey, ""), MEL.connect_material_expressions(amount, "", grey, "Fraction"),
              MEL.connect_material_expressions(grey, "", mul, "A"), MEL.connect_material_expressions(tint, "", mul, "B"),
              MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR),
              MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)]
        if not all(ok):
            raise RuntimeError("M_KU_PoleWood: links %s" % ok)
        MEL.recompile_material(m)
        EAL.save_loaded_asset(m, False)
        _ASSETS[path] = m
    return asset(path)


def step_props():
    W.require_map()
    W.clear_prefix(PREFIX + "Prop_")
    placed, missing = 0, {}
    for e in dress()["props"]:
        if asset(e["bp"]) is None:
            missing[e["bp"]] = missing.get(e["bp"], 0) + 1
            continue
        a = spawn(e["bp"], "Prop_" + e["label"], e["x"], e["y"], gz(e["x"], e["y"]) + e.get("dz", 0.0), e["yaw"], e["folder"],
                  e.get("pitch", 0.0), e.get("roll", 0.0), e.get("scale"))
        for k, v in (e.get("set") or {}).items():
            a.set_editor_property(k, v)
        set_crush_sound(a, e["bp"])
        if e.get("wood"):
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                for i in range(c.get_num_materials()):
                    c.set_material(i, pole_wood())
        if "Destroyed" in e["bp"] or "BuriedArmour" in e["bp"]:               # the scorch under a wreck must not paint the hull black
            for c in a.get_components_by_class(unreal.MeshComponent):
                c.set_editor_property("receives_decals", False)
        placed += 1
    log("props %d, missing %s" % (placed, missing or "none"))


def step_decals():
    W.require_map()
    W.clear_prefix(PREFIX + "Decal_")
    missing, n = set(), 0
    for e in dress()["decals"]:
        mat = asset(e["mat"])
        if mat is None:
            missing.add(e["mat"])
            continue
        a = sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], gz(e["x"], e["y"]) + 20.0),
                                         unreal.Rotator(0.0, -90.0, e["yaw"]))
        c = a.get_component_by_class(unreal.DecalComponent)
        c.set_decal_material(mat)
        c.set_editor_property("decal_size", unreal.Vector(e.get("depth", 250.0), e["half"], e.get("half2", e["half"])))
        c.set_editor_property("fade_screen_size", 0.0)
        c.set_editor_property("sort_order", e.get("sort", 0))
        a.set_actor_label("%sDecal_%03d" % (PREFIX, n))
        a.set_folder_path(FOLDER + "Decals")
        n += 1
    log("decals %d, missing %s" % (n, sorted(missing) or "none"))


def step_foliage():
    """Plants from ku_vegetation.py into the engine's foliage actor (an AI truck clears that where it unfolds; a plain mesh holder it does
    not). The old foliage actor goes first: running it twice must not double the plants. Heights come from the terrain file."""
    W.require_map()
    maths, types, total = unreal.MathLibrary, "/Game/RTS_Survival/Blueprints/Environment/Kursk/Vegetation/FoliageTypes/", 0
    old = [a for a in W.all_actors() if isinstance(a, unreal.InstancedFoliageActor)]
    other = [c.static_mesh.get_name() for a in old for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent) if c.static_mesh and not c.static_mesh.get_name().startswith("SM_KUV_") and c.get_instance_count()]
    if other:
        raise RuntimeError("the foliage actor also holds plants that are not from here: %s" % other)
    for a in old:                                                              # a clean start, also when a kind of plant was dropped or renamed
        unreal.get_editor_subsystem(unreal.EditorActorSubsystem).destroy_actor(a)
    for name, rows in dress()["foliage"].items():
        kind = asset(types + "FT_KUV_" + name)
        if kind is None:
            raise RuntimeError("missing foliage type " + name)
        spots = []
        for x, y, z, yaw, nx, ny, k in rows:
            up, a = unreal.Vector(nx, ny, math.sqrt(max(0.0, 1.0 - nx * nx - ny * ny))), math.radians(yaw)
            spots.append(unreal.Transform(unreal.Vector(x, y, z), maths.make_rot_from_zx(up, unreal.Vector(math.cos(a), math.sin(a), 0.0)), unreal.Vector(k, k, k)))
        unreal.InstancedFoliageActor.add_instances(W.world(), kind, spots)
        total += len(spots)
    got = sum(c.get_instance_count() for a in W.all_actors() if isinstance(a, unreal.InstancedFoliageActor) for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent))
    unreal.SystemLibrary.execute_console_command(W.world(), "foliage.RebuildFoliageTrees")     # a scripted add leaves the cull tree empty: nothing would draw
    log("foliage %d plants, %d in the map" % (total, got))
    if got != total:
        raise RuntimeError("foliage: %d plants wanted, %d there" % (total, got))


def check_foliage():
    """Only after the map was loaded again (right after a rebuild the sizes are stale, the saved map is fine): a kind without a size would not draw."""
    parts = [c for a in W.all_actors() if isinstance(a, unreal.InstancedFoliageActor) for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent)]
    flat = [c.static_mesh.get_name() for c in parts if unreal.SystemLibrary.get_component_bounds(c)[2] < 1000.0]
    print("FOLIAGE %s: %d plants of %d kinds, without a size: %s" % ("CHECK" if flat or not parts else "OK", sum(c.get_instance_count() for c in parts), len(parts), flat))


def step_bakes():
    for cmd in ("RTS.GroundSurface.BakeSurfaceMap", "RTS.AmbientFx.BakeSandMask"):
        unreal.SystemLibrary.execute_console_command(W.world(), cmd)


def step_rebuild(landscape=True, light=True):
    """One pass after ku_terrain_gen.py. landscape: True new, "heights" heights only, False leave."""
    W.require_map()
    W.LAYOUT, W.HEIGHTS = {}, None
    L()
    if landscape == "heights":
        W.step_reimport_heights()
    elif landscape:
        W.step_landscape()
        no_baked_collision()
        W.step_fit_level_actors()
    if light:
        import ku_light
        importlib.reload(ku_light)
        ku_light.apply()
    step_gameplay()
    step_mission()
    step_water()
    step_navboxes()
    step_splines()
    step_props()
    step_decals()
    step_foliage()
    step_bakes()
    log("rebuild done")


def readback():
    counts = {}
    for a in W.all_actors():
        lab = a.get_actor_label()
        if lab.startswith(PREFIX):
            k = "_".join(lab.split("_")[1:3]) if lab.startswith(PREFIX + "Spl") else lab.split("_")[1]
            counts[k] = counts.get(k, 0) + 1
    print(json.dumps(counts, indent=0))


def rebuild_all(landscape=False, light=True):
    """step_rebuild, then navmesh and save, but only when every step went through: _defer = G.rebuild_all()"""
    step_rebuild(landscape=landscape, light=light)
    return W.rebuild_nav_and_save()
