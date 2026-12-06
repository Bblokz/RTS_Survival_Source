"""In-editor build of SK_Leitungsbruch, a 1v1 desert skirmish map made as a homage to C&C3's Pipeline Problems.

Design: MapDesigner/Skirmish/Leitungsbruch/LB_Design.md and leitungsbruch.layout.json (gen_leitungsbruch.py). Terrain:
MapDesigner/Skirmish/Leitungsbruch/lb_terrain_gen.py -> Saved/SkirmishMaps/Leitungsbruch/terrain. Runs inside a
throwaway DebugGame editor driven by lb_editor_server.py / lb_cmd.py (the pipe nav property PieceNavArea needs the
DebugGame DLL until the Development editor DLL is rebuilt):

    import importlib, sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import lb_map_build as lb; importlib.reload(lb)
    lb.step_base()            # copy the template, strip it, DesertPaintable landscape, level actors, FirstMission light
    lb.step_gameplay()        # skirmish AI controller, resources, pipelines, capture points, roads
    _defer = lb.W.rebuild_nav_and_save()

Reuses wismut_map_build (EnemyItemMaps) for the generic steps by retargeting its module globals, as dfs_map_build does.
Every placed actor has the LB_ label prefix and sits under the outliner folder Leitungsbruch/.
"""
import importlib
import json
import math
import os
import random
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/EnemyItemMaps")
import wismut_map_build as W  # noqa: E402

importlib.reload(W)

SAVED = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Leitungsbruch/"
NAV_MAX_SEARCH_NODES = 8192          # not applied: see step_navdata
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Leitungsbruch"
DATA = MAP_PATH + "/"                      # owner rule: the map's data assets in a folder named like the map
PREFIX, FOLDER = "LB_", "Leitungsbruch/"
LS = "/Game/RTS_Survival/Materials/ground/Landscape/DesertPaintable/"
LANDSCAPE_MI = DATA + "MI_LB_Landscape_DesertPaintable"
PROBE_FILE = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/probe_firstmission.json"
W.MAP_PATH = MAP_PATH
W.LAYOUT_FILE = SAVED + "terrain/LB_layout.json"
W.SHOTS = SAVED + "shots/"
W.LANDSCAPE_LABEL = PREFIX + "Landscape"
W.LANDSCAPE_MATERIAL = LANDSCAPE_MI
W.LAYER_INFOS = {name: LS + "%s_LayerInfo" % name for name in
                 ("Sand", "DesertGravel", "DesertRockDark", "ScorchSandyStone", "Weedy", "ScorchConcrete")}
W.PREFIX, W.FOLDER = PREFIX, FOLDER
W.Z_LOW, W.Z_HIGH = -500.0, 3500.0
W.NAV_LOW, W.NAV_HIGH = -400.0, 2600.0
AI_PLAYER = 2
REPORT = []

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
PIPES = {                                   # pipe kind -> destructible spline Blueprint
    "main": ENV + "CrushableInstancedActor/BP_DestSpline_RefineryYellow",
    "feeder": ENV + "CrushableInstancedActor/BP_DestSpline_RefineryYellow",   # r6 (fan): red read as candy stripes on the minimap
    "stub": ENV + "CrushableInstancedActor/BP_DestSpline_OldPipes",
}
# uniform actor scale per pipe kind: the meshes are 36-77 cm thick, too thin to read as C&C pipelines from the RTS
# camera. Points are then spaced scale x native piece length so no piece is squashed (owner rule: ~one mesh length).
PIPE_SCALE = {"main": 2.2, "feeder": 2.6, "stub": 1.7}
CAPTURES = {
    "BP_SupplyPoint_TowerCrane": ENV + "SupplyPoint/BP_SupplyPoint_TowerCrane",
    "BP_CaptureBunker_37MM": ENV + "CaptureObjects/Bunkers/BP_CaptureBunker_37MM",
    "BP_CaptureGerPit_Flak88": ENV + "CaptureObjects/GerPits/BP_CaptureGerPit_Flak88",
    "BP_GarrisonableBuilding": ENV + "DestructableEnvActor/GarrisonableBuildings/PostApoNuclear/Garrison_PostApo_LargeHorizontal",
}
# radixite per field size: node offsets (cm) and Blueprints
RADIXITE = {
    "small": [((0, 0), "Resource_Radixite_Crystal_Large"), ((650, 520), "Resource_Radixite_Crystal")],
    "normal": [((0, 0), "Resource_Radixite_Crystal_Large"), ((700, 450), "Resource_Radixite_Crystal_LargePoint"),
               ((-520, 640), "Resource_Radixite_Crystal")],
    # smoke run 1: 4 rich nodes out-scored the home pair and the AI's first refinery went to the exposed flank; the rich
    # field now holds 3 regrowing nodes (rich over time, not at minute one) and home is a full 3-node field
    "home": [((0, 0), "Resource_Radixite_Crystal_Large"), ((750, 500), "Resource_Radixite_Crystal_Large"),
             ((-520, 640), "Resource_Radixite_Crystal")],
    # round 1 (balance critic): one regrowing node per field, so "rich" means rich over time, not a turtle bank
    # round 3 (balance): the safe home economy was 57 % of the map's radixite; the rich field loses its regrowing node
    # and one Large, both regrowing nodes now sit at the contested mid field outside the pipe
    # round 4 (balance): with every regrowing node in the middle, the winner of the first mid fight snowballed; the
    # rich field gets one regrowing node back and the mid field keeps one
    # round 6 (balance): 59 % of own-side radixite behind your own wall rewarded turtling: the rich field stops
    # regrowing and the contested Pumpwerk node regrows instead
    "rich": [((0, 0), "Resource_Radixite_Crystal_Large"), ((-600, 700), "Resource_Radixite_Crystal")],
    "mid": [((0, 0), "Resource_Radixite_Crystal_Large"), ((760, -420), "Resource_Radixite_Crystal_Large"),
            ((-560, -700), "Resource_Radixite_Crystal_LargeWithGrowth")],
    # round 3 (balance): the centre field was not mirrored (a north-side regrowing node); symmetric about x = 0 now
    "centre": [((0, 0), "Resource_Radixite_Crystal_LargeWithGrowth"), ((-700, 600), "Resource_Radixite_Crystal_Large"),
               ((700, 600), "Resource_Radixite_Crystal_Large")],
    "single": [((0, 0), "Resource_Radixite_Crystal_Large")],
    "pump": [((0, 0), "Resource_Radixite_Crystal_LargeWithGrowth")],
}
METAL = {          # metal feature id stem -> Blueprint(s)
    # smoke run 2: the metal tower (75 metal) gave home no balanced-supply bonus and the flank won again
    # round 1 smoke: home (rdx + 2 barrels) lost to the rich field + water tank; home now holds a tank too
    "home_metal": ["Resource_Metal_BrokenWaterTank", "Resource_Metal_Barrels"],
    "rich_metal": ["Resource_Metal_BrokenWaterTank", "Resource_Metal_Barrels"],
    "tank_metal": ["Resource_Metal_Barrels"],          # r8 (balance): the second pile moved to the west lane
    # round 2 (balance): the 3,800 Ruin1 in the Hufeisen pulled the AI's refinery into no-man's land (2*min term);
    # the jackpot moves to the Pumpwerk strip (score ~1,800: the AI never walks there), mid gets a water tank
    # round 4 (balance): the water tank made the exposed mid field the AI's second refinery in ~31 % of simulated rolls
    "mid_metal": ["Resource_Metal_BrokenWaterTank"],   # round 6 (balance): settles the AI's third site
    "west_metal": ["Resource_Metal_Rails", "Resource_Metal_Barrels"],
    "centre_metal": ["Resource_Metal_BrokenWaterTank"],
    "pump_metal": ["Resource_Metal_Ruin1"],
}


def log(text):
    REPORT.append(str(text))
    W.log("LB " + str(text))


def L():
    if not W.LAYOUT:
        W.load_layout()
    if not any(f["id"] == "hq" for f in W.LAYOUT["features"]):
        start = dict(next(f for f in W.LAYOUT["features"] if f["id"] == "start_s"))
        start["id"] = "hq"                 # wismut's step_fit_level_actors places the player start at feature "hq"
        W.LAYOUT["features"].append(start)
    return W.LAYOUT


def feat(fid):
    L()
    return W.feature(fid)


def xy(fid):
    return feat(fid)["points"][0]


def gz(x, y):
    return W.ground_z(x, y)


def actors_sub():
    return W.actors_sub()


_ASSETS = {}


def spawn_asset(asset, location, rotation=None):
    """Spawn a Blueprint from its asset (UActorFactoryBlueprint). Spawning by class falls back to the viewport placement
    transform when no factory takes the class, which divides by zero in a -nullrhi editor."""
    if asset not in _ASSETS:
        _ASSETS[asset] = unreal.load_asset(asset)
    obj = _ASSETS[asset]
    if obj is None:
        raise RuntimeError("missing " + asset)
    actor = actors_sub().spawn_actor_from_object(obj, location, rotation or unreal.Rotator(0.0, 0.0, 0.0))
    if actor is None:
        raise RuntimeError("spawn failed for " + asset)
    return actor


def spawn_bp(asset, label, x, y, yaw, folder, dz=0.0, z=None):
    zz = (gz(x, y) if z is None else z) + dz
    actor = spawn_asset(asset, unreal.Vector(x, y, zz), unreal.Rotator(0.0, 0.0, yaw))
    actor.set_actor_label(PREFIX + label)
    actor.set_folder_path(FOLDER + folder)
    return actor


def set_prop(obj, names, value):
    """Set the first of several python spellings of a property (bFoo -> foo / b_foo) that exists."""
    for name in names:
        try:
            obj.set_editor_property(name, value)
            return name
        except Exception:
            continue
    raise RuntimeError("no property %s on %s" % (names, obj.get_name()))


def mirror_yaw(fid, yaw_south):
    """South features use yaw_south; their north mirror (x -> -x) faces 180 - yaw."""
    return yaw_south if fid.endswith("_s") else 180.0 - yaw_south


# ======================================================================================================== base
def reset_landscape_mi():
    """The map-local landscape MI (parent MI_RTS_Landscape_DesertPaintable): drop the probe overrides, keep the parent."""
    mi = unreal.load_asset(LANDSCAPE_MI)
    if mi is None:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mi = tools.create_asset(LANDSCAPE_MI.rsplit("/", 1)[1], DATA.rstrip("/"), unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", unreal.load_asset(LS + "MI_RTS_Landscape_DesertPaintable"))
    unreal.MaterialEditingLibrary.clear_all_material_instance_parameters(mi)
    unreal.MaterialEditingLibrary.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    log("landscape MI reset to parent values: %s" % LANDSCAPE_MI)
    return mi


def tune_landscape_mi(scalars=None, vectors=None):
    mi = unreal.load_asset(LANDSCAPE_MI)
    for name, value in (scalars or {}).items():
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, name, float(value))
    for name, value in (vectors or {}).items():
        unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi, name, unreal.LinearColor(*value))
    unreal.MaterialEditingLibrary.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    log("landscape MI tuned %s %s" % (scalars, vectors))


# round 3 (art + fan): high-key peach with no dark anchor -> more contrast, a red/green cut, a darker ground; concrete
# slabs twice as big again (the repeat read every third slab). The grade is gameplay-only: the minimap capture runs
# without post-processing, so only albedo (paint, brightness, rock MI) reaches it.
LOOK = {"sat": 0.76, "gain": (0.91, 0.95, 0.90), "contrast": 1.17,
        "landscape": {"Brightness": 0.47, "ScorchConcreteTillingMlt": 0.2}}   # shared parent 0.592; r7 (art): smaller slabs
LANDSCAPE_MI = "/Game/RTS_Survival/Maps/Skirmish/SK_Leitungsbruch/MI_LB_Landscape_DesertPaintable"


def step_landscape_look():
    mi = unreal.load_asset(LANDSCAPE_MI)
    for k, v in LOOK["landscape"].items():
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, k, v)
    unreal.MaterialEditingLibrary.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    log("landscape look %s" % LOOK["landscape"])


def step_lighting():
    """Ger_FirstMission's desert daylight (probe json from dfs_map_build.probe_firstmission)."""
    W.require_map()
    p = json.load(open(PROBE_FILE))
    report = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name == "DirectionalLight":
            s = p["sun"]
            comp = actor.light_component
            comp.set_intensity(s["intensity"])
            k = 255.0 if max(s["color"]) > 1.5 else 1.0
            comp.set_light_color(unreal.LinearColor(s["color"][0] / k, s["color"][1] / k, s["color"][2] / k, 1.0))
            comp.set_editor_property("use_temperature", bool(s["use_temp"]))
            comp.set_editor_property("temperature", s["temp"])
            comp.set_editor_property("atmosphere_sun_light", True)
            actor.set_actor_rotation(unreal.Rotator(s["rot"][0], s["rot"][1], s["rot"][2]), False)
            report.append("sun")
        elif name == "SkyLight":
            s = p["sky"]
            comp = actor.light_component
            if s.get("cubemap"):
                comp.set_editor_property("cubemap", unreal.load_asset(s["cubemap"].split(".")[0]))
            comp.set_intensity(s["intensity"])
            k = 255.0 if max(s["color"]) > 1.5 else 1.0
            comp.set_light_color(unreal.LinearColor(s["color"][0] / k, s["color"][1] / k, s["color"][2] / k, 1.0))
            comp.recapture_sky()
            report.append("sky")
        elif name == "ExponentialHeightFog" and "fog" not in p:
            actors_sub().destroy_actor(actor)
            report.append("fog removed")
        elif name == "PostProcessVolume":
            st = actor.settings
            # round 2 look grade (art critic: peach-orange, not the reference's muted khaki); tested A..H, G picked
            st.set_editor_property("override_color_saturation", True)
            st.set_editor_property("color_saturation", unreal.Vector4(1.0, 1.0, 1.0, LOOK["sat"]))
            st.set_editor_property("override_color_gain", True)
            st.set_editor_property("color_gain", unreal.Vector4(*LOOK["gain"], 1.0))
            st.set_editor_property("override_color_contrast", True)
            st.set_editor_property("color_contrast", unreal.Vector4(1.0, 1.0, 1.0, LOOK["contrast"]))
            st.set_editor_property("override_auto_exposure_min_brightness", False)
            st.set_editor_property("override_auto_exposure_max_brightness", False)
            st.set_editor_property("override_auto_exposure_bias", True)
            st.set_editor_property("auto_exposure_bias", -0.5)
            actor.set_editor_property("settings", st)
            report.append("post")
    if not [a for a in W.all_actors() if a.get_class().get_name() == "SkyAtmosphere"]:
        sky = actors_sub().spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0))
        sky.set_actor_label("SkyAtmosphere")
        report.append("sky atmosphere added")
    log("lighting %s" % report)


def no_baked_collision():
    """bBakeMaterialPositionOffsetIntoCollision makes every save render grass maps (GPU): off, so the map saves under
    -nullrhi too (our landscape material has no world position offset)."""
    count = 0
    for actor in W.all_actors():
        if isinstance(actor, unreal.LandscapeProxy):
            actor.set_editor_property("bake_material_position_offset_into_collision", False)
            count += 1
    return count


def step_duplicate():
    """Open the template, switch off baked collision in memory, save it AS the new map (the template file is untouched)."""
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
        no_baked_collision()
    else:
        unreal.EditorLoadingAndSavingUtils.load_map(W.TEMPLATE_MAP)
        n = no_baked_collision()
        ok = unreal.EditorLoadingAndSavingUtils.save_map(W.world(), MAP_PATH)
        log("template saved as %s: %s (%d landscapes unbaked)" % (MAP_PATH, ok, n))
        unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
        no_baked_collision()
    W.require_map()


def step_base():
    L()
    reset_landscape_mi()
    step_duplicate()
    L()
    W.step_strip()
    W.step_landscape()
    no_baked_collision()
    W.step_fit_level_actors()
    for actor in W.all_actors():           # the human (south) looks north, toward the pipelines and the enemy
        if actor.get_class().get_name() == "RTS_PLayerStart_C":
            actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
    step_lighting()
    step_landscape_look()
    log("base done")


# ======================================================================================================== gameplay
AI_BP = DATA + "BP_LB_SkirmishAI"


def skirmish_ai_class():
    if not unreal.EditorAssetLibrary.does_asset_exist(AI_BP):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.SkirmishEnemyController)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(AI_BP.rsplit("/", 1)[1], DATA.rstrip("/"), None, factory)
        unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
        log("created " + AI_BP)
    return unreal.EditorAssetLibrary.load_blueprint_class(AI_BP)


def step_controller():
    """Replace the template's mission enemy controller with a skirmish AI on the north start (slot 2). The controller's
    location is the AI's home anchor (build search, refinery scoring), so it stands on the ground at start_n."""
    W.require_map()
    removed = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name in ("RTS_BP_EnemyController_C", "SkirmishEnemyController", "BP_LB_SkirmishAI_C") or actor.get_actor_label().startswith(PREFIX + "SkirmishAI"):
            removed.append(actor.get_actor_label())
            actors_sub().destroy_actor(actor)
    x, y = xy("start_n")
    # a native class has no actor factory: the editor subsystem would ask the (0-size, -nullrhi) viewport for a placement
    # transform and crash. A map-local Blueprint child spawns through the Blueprint factory.
    skirmish_ai_class()
    ai = spawn_asset(AI_BP, unreal.Vector(x, y, gz(x, y) + 50.0), unreal.Rotator(0.0, 0.0, 180.0))
    ai.set_actor_label(PREFIX + "SkirmishAI_North")
    ai.set_folder_path(FOLDER + "Players")
    ai.set_editor_property("controlled_player", AI_PLAYER)
    set_prop(ai, ("strike_division", "b_strike_division", "bStrikeDivision"), False)
    ai.set_editor_property("personality", unreal.SkirmishPersonality.BALANCED)
    ai.set_editor_property("build_focus", unreal.SkirmishBuildFocus.NORMAL)
    log("controller: removed %s, skirmish AI player %d at (%.0f, %.0f)" % (removed, AI_PLAYER, x, y))
    return ai


def _spawn_res(bp, label, x, y, yaw, folder):
    return spawn_bp(RES + bp, label, x, y, yaw, folder)


def step_resources():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Res_")
    rng = random.Random(1907)
    placed = []
    for f in L()["features"]:
        if f["kind"] != "resource" or f["id"] == "hq":
            continue
        x, y = f["points"][0]
        sgn = -1.0 if f["id"].endswith("_n") else 1.0      # mirror the node offsets with the map (x -> -x)
        if f["raw"].get("resource") == "radixite":
            size = f["raw"].get("size", "normal")
            for i, ((dx, dy), bp) in enumerate(RADIXITE[size]):
                yaw = (rng.uniform(0, 360) if sgn > 0 else 0.0)
                a = _spawn_res("Radixite/" + bp, "Res_%s_%d" % (f["id"], i), x + sgn * dx, y + dy, yaw, "Resources/Radixite")
                placed.append(a.get_actor_label())
        else:
            stem = f["id"].rsplit("_", 1)[0] if f["id"].endswith(("_s", "_n")) else f["id"]
            for i, bp in enumerate(METAL[stem]):
                dx, dy = (0.0, 0.0) if i == 0 else ((600.0, -900.0) if stem == "west_metal" else (500.0, 900.0))
                yaw = 90.0 if f["id"].endswith("_s") or not f["id"].endswith("_n") else 270.0
                a = _spawn_res("Metal/" + bp, "Res_%s_%d" % (f["id"], i), x + sgn * dx, y + dy, yaw, "Resources/Metal")
                placed.append(a.get_actor_label())
    # mirrored radixite keeps the same random yaw as its south twin
    by = W.by_label()
    for label in placed:
        if "_n_" in label:
            twin = by.get(label.replace("_n_", "_s_"))
            if twin is not None:
                r = twin.get_actor_rotation()
                by[label].set_actor_rotation(unreal.Rotator(0.0, 0.0, 180.0 - r.yaw), False)
    # r6 (tech): fields on the centre line (no side suffix) mirror inside themselves: a crystal at +dx takes 180 - yaw of
    # its -dx twin, crystals on the axis face 90
    for f in L()["features"]:
        if f["kind"] != "resource" or f["raw"].get("resource") != "radixite" or f["id"].endswith(("_s", "_n")):
            continue
        nodes = RADIXITE[f["raw"].get("size", "normal")]
        for i, ((dx, dy), _bp) in enumerate(nodes):
            a = by.get(PREFIX + "Res_%s_%d" % (f["id"], i)) or by.get("Res_%s_%d" % (f["id"], i))
            if a is None:
                continue
            if abs(dx) < 1.0:
                a.set_actor_rotation(unreal.Rotator(0.0, 0.0, 90.0), False)
            elif dx > 0:
                j = next((k for k, ((ex, ey), _b) in enumerate(nodes) if abs(ex + dx) < 1.0 and abs(ey - dy) < 1.0), None)
                t = None if j is None else (by.get(PREFIX + "Res_%s_%d" % (f["id"], j)) or by.get("Res_%s_%d" % (f["id"], j)))
                if t is not None:
                    a.set_actor_rotation(unreal.Rotator(0.0, 0.0, 180.0 - t.get_actor_rotation().yaw), False)
    log("resources: removed %d, placed %d" % (removed, len(placed)))
    return placed


# ---- pipelines --------------------------------------------------------------------------------------------------
def _piece_length(bp):
    cls = unreal.EditorAssetLibrary.load_blueprint_class(bp)
    cdo = unreal.get_default_object(cls)
    mesh = cdo.get_editor_property("piece_mesh")
    box = mesh.get_bounding_box()
    return box.max.x - box.min.x, (box.max.y - box.min.y) / 2.0, (box.max.z - box.min.z) / 2.0


def _cum(points):
    cum = [0.0]
    for (ax, ay), (bx, by) in zip(points, points[1:]):
        cum.append(cum[-1] + math.hypot(bx - ax, by - ay))
    return cum


def _at_s(points, cum, s):
    for i in range(len(points) - 1):
        if cum[i + 1] >= s or i == len(points) - 2:
            t = (s - cum[i]) / max(1e-6, cum[i + 1] - cum[i])
            (ax, ay), (bx, by) = points[i], points[i + 1]
            return ax + t * (bx - ax), ay + t * (by - ay)


def _split_gaps(points, gaps):
    """Cut a polyline at the gap features (centre + width, measured along the line): returns the solid runs, each a
    polyline keeping the original corners."""
    points = [tuple(p) for p in points]
    cum = _cum(points)
    length = cum[-1]
    cuts = []
    for g in gaps:
        gx, gy = g["points"][0]
        best = (1e18, 0.0)
        for i, ((ax, ay), (bx, by)) in enumerate(zip(points, points[1:])):
            dx, dy = bx - ax, by - ay
            L2 = dx * dx + dy * dy + 1e-9
            t = max(0.0, min(1.0, ((gx - ax) * dx + (gy - ay) * dy) / L2))
            d = math.hypot(gx - ax - t * dx, gy - ay - t * dy)
            if d < best[0]:
                best = (d, cum[i] + t * math.sqrt(L2))
        half = g["raw"].get("width", 1600) / 2.0
        cuts.append((best[1] - half, best[1] + half))
    cuts.sort()
    runs, s0 = [], 0.0
    for c0, c1 in cuts:
        if c0 > s0:
            runs.append((s0, c0))
        s0 = max(s0, c1)
    if s0 < length:
        runs.append((s0, length))
    out = []
    for r0, r1 in runs:
        if r1 - r0 <= 200.0:
            continue
        pts = [_at_s(points, cum, r0)] + [points[i] for i in range(1, len(points) - 1) if r0 < cum[i] < r1] +               [_at_s(points, cum, r1)]
        out.append(pts)
    return out


def _pipe_points(run, piece):
    """Points about one piece length apart (owner rule) on every leg of the run, each leg a whole number of pieces;
    corners stay points, so bends are welded elbows. Returns (points, mean step)."""
    out = [tuple(run[0])]
    steps = []
    for (ax, ay), (bx, by) in zip(run, run[1:]):
        length = math.hypot(bx - ax, by - ay)
        if length < 1.0:
            continue
        n = max(1, int(round(length / piece)))
        step = length / n
        steps.append(step)
        ux, uy = (bx - ax) / length, (by - ay) / length
        out += [(ax + ux * step * k, ay + uy * step * k) for k in range(1, n + 1)]
    return out, sum(steps) / max(1, len(steps))


def step_pipes():
    """Destructible spline pipelines: vehicles crush them, infantry path round through the gaps
    (per-piece nav box with UNavArea_BreachableAnyVehicle, added at BeginPlay)."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Pipe_")
    nav_area = unreal.NavArea_BreachableAnyVehicle
    lengths = {}
    out = []
    for p in L()["paths"]:
        kind = p.get("raw", {}).get("pipe") if isinstance(p.get("raw"), dict) else p.get("pipe")
        if kind is None:
            continue
        bp = PIPES[kind]
        if bp not in lengths:
            lengths[bp] = _piece_length(bp)
        native, half_w, half_h = lengths[bp]
        scale = PIPE_SCALE[kind]
        piece = native * scale
        gaps = [feat(g) for g in (p.get("raw", {}).get("gaps") or p.get("gaps") or [])]
        for ri, run in enumerate(_split_gaps(p["points"], gaps)):
            pts, step = _pipe_points(run, piece)
            x0, y0 = pts[0]
            lift = half_h * scale - 8.0           # resting on the ground, sunk a little into the gravel berm
            actor = spawn_asset(bp, unreal.Vector(x0, y0, gz(x0, y0) + lift))
            actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
            actor.set_actor_label("%sPipe_%s_%d" % (PREFIX, p["id"], ri))
            actor.set_folder_path(FOLDER + "Pipelines")
            spline = actor.get_component_by_class(unreal.SplineComponent)
            # r8 (tech): the Kran stub's last point sat on the cliff top and its last piece floated 1.9 m over the
            # foot: a run climbs at most 1.5 m per point, so an end pushed into a cliff stays buried in the face
            zs = []
            for x, y in pts:
                z = gz(x, y) + lift
                zs.append(min(z, zs[-1] + 150.0) if zs else z)
            spline.set_spline_points([unreal.Vector(x, y, z) for (x, y), z in zip(pts, zs)],
                                     unreal.SplineCoordinateSpace.WORLD, True)
            for i in range(spline.get_number_of_spline_points()):
                spline.set_spline_point_type(i, unreal.SplinePointType.LINEAR, True)
            actor.set_editor_property("PieceNavArea", nav_area)
            actor.set_editor_property("PieceNavHalfWidth", half_w * scale + 60.0)
            actor.set_editor_property("PieceNavHalfHeight", max(200.0, half_h * scale + 150.0))
            out.append("%s: x%.1f, %d pieces of %.0f cm (scaled native %.0f)" % (
                actor.get_actor_label(), scale, len(pts) - 1, step, piece))
    log("pipes: removed %d; %s" % (removed, out))
    return out


# ---- capture points -----------------------------------------------------------------------------------------------
CAPTURE_YAW = {"kran": 45.0, "gap_bunker": 0.0, "funk_pit": 90.0, "pump_house": 0.0}


def step_captures():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Cap_")
    placed = []
    for f in L()["features"]:
        if f["kind"] != "capture":
            continue
        asset = CAPTURES[f["raw"]["object"]]
        stem = f["id"].rsplit("_", 1)[0] if f["id"].endswith(("_s", "_n")) else f["id"]
        yaw = mirror_yaw(f["id"], CAPTURE_YAW.get(stem, 0.0)) if f["id"].endswith(("_s", "_n")) else CAPTURE_YAW.get(stem, 0.0)
        x, y = f["points"][0]
        actor = spawn_bp(asset, "Cap_" + f["id"], x, y, yaw, "Capture")
        if "SupplyPoint" in asset:
            st = actor.get_editor_property("supply_point_settings")
            st.set_editor_property("initial_owning_player", 0)            # neutral at the start
            st.set_editor_property("enemy_can_capture", True)            # skirmish: either side may take it
            actor.set_editor_property("supply_point_settings", st)
        placed.append(actor.get_actor_label())
    log("captures: removed %d, placed %s" % (removed, placed))
    return placed


# ---- roads --------------------------------------------------------------------------------------------------------
def path_actor(label, bp, points, width, material=None):
    """wismut _path_actor, spawned from the Blueprint asset (see spawn_asset)."""
    first = points[0]
    actor = spawn_asset(W.PATH_ROOT + bp, unreal.Vector(first[0], first[1], gz(first[0], first[1]) + 150.0))
    actor.set_actor_label(label)
    actor.set_folder_path(FOLDER + "Roads")
    spline = actor.get_component_by_class(unreal.SplineComponent)
    spline.set_spline_points([unreal.Vector(x, y, gz(x, y) + 150.0) for x, y in points],
                             unreal.SplineCoordinateSpace.WORLD, True)
    spline.set_editor_property("spline_has_been_edited", True)
    if material is not None:
        actor.set_editor_property("PathMaterial", material)
    actor.set_editor_property("PathWidth", width + 1.0)
    actor.set_editor_property("PathWidth", width)
    return actor


ROAD_SPLINES = False


def step_roads():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Road_")
    worn = unreal.load_asset(W.PATH_ROOT + "Road/MI_GroundPath_Road_WarTorn")
    # round 3: the road splines (war-torn and two-track alike) render as white stripes in the game's minimap capture,
    # the brightest lines on it; the original's minimap shows none. Tracks are landscape paint only
    # (ScorchSandyStone bands from lb_terrain_gen). Set ROAD_SPLINES = True to bring the splines back.
    for p in (L()["paths"] if ROAD_SPLINES else []):
        if p["kind"] != "track":
            continue
        width = p.get("width") or p.get("raw", {}).get("width", 800)
        if False:      # round 2 (art): the war-torn road read as a glowing white band; every road is a two-track now
            path_actor(PREFIX + "Road_" + p["id"], "Road/BP_GroundPathSpline_Road", W._resample(p["points"], 1200.0),
                          width * 0.8, worn)
        else:
            path_actor(PREFIX + "Road_" + p["id"], "BP_GroundPathSpline_TwoTrack", W._resample(p["points"], 1500.0),
                          width * 0.6)
    log("roads: removed %d" % removed)


def step_player_start():
    """r6 (tech): the PlayerStart stood 5 m off its layout spot (step_rebuild never refit it): put it on start_s."""
    x, y = feat("start_s")["points"][0]
    for actor in W.all_actors():
        # r8 (tech): every PlayerStart, not only the RTS one: a stale engine PlayerStart at (-29000, 0) was the first
        # one the smoke found
        if isinstance(actor, unreal.PlayerStart) or actor.get_class().get_name().lower() == "rts_playerstart_c":
            actor.set_actor_location(unreal.Vector(x, y, gz(x, y) + 100.0), False, False)
            actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
            log("player start at (%d, %d)" % (x, y))


def step_gameplay():
    step_player_start()
    step_controller()
    step_resources()
    step_pipes()
    step_captures()
    step_roads()
    log("gameplay done")


# ======================================================================================================== dressing
DRESS_FILE = SAVED + "terrain/LB_dress.json"


def _rock_host(label, folder):
    """An empty StaticMeshActor as the host of instanced rocks (spawned from a mesh asset: factory path, -nullrhi safe)."""
    actor = spawn_asset("/Engine/BasicShapes/Cube", unreal.Vector(0.0, 0.0, -5000.0))
    comp = actor.static_mesh_component
    comp.set_static_mesh(None)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("can_ever_affect_navigation", False)
    actor.set_actor_location(unreal.Vector(0.0, 0.0, 0.0), False, False)
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


DARK_ROCK_MI = "/Game/RTS_Survival/Maps/Skirmish/SK_Leitungsbruch/MI_LB_DarkRock"
# Pipeline Problems' outcrops are dark brown-grey against pale sand; the shared MI_DesertRock picks up 80 % ground dust
# from the RVT and reads pale gold from the RTS camera. Map-local child, the shared one stays untouched.
# round 3: the top-down camera sees mostly up-facing rock, where the dust lerp (DustColor) dominated the dark tint
DARK_ROCK = {"scalar": {"DustAmount": 0.06, "GroundFromRVT": 0.0, "ContactStrength": 0.35, "CavityStrength": 1.0},
             "vector": {"RockTint": (0.024, 0.015, 0.010), "DustColor": (0.09, 0.05, 0.03),
                        "GroundColor": (0.10, 0.05, 0.025)}}
# (round 2 look test: RockTint 0.02 + no dust reads dark brown like the reference; 0.20 tint + 0.28 dust barely moved)


def dark_rock_mi():
    """Create or retune MI_LB_DarkRock (child of MI_DesertRock) and save it."""
    mi = unreal.load_asset(DARK_ROCK_MI)
    if mi is None:
        folder, name = DARK_ROCK_MI.rsplit("/", 1)
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.MaterialInstanceConstant,
                                                                      unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", unreal.load_asset(
            "/Game/RTS_Survival/Blueprints/Environment/Desert/DesertRocks/Materials/MI_DesertRock"))
    lib = unreal.MaterialEditingLibrary
    for k, v in DARK_ROCK["scalar"].items():
        lib.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, (r, g, b) in DARK_ROCK["vector"].items():
        lib.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(r, g, b, 1.0))
    lib.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    return mi


def step_rocks():
    W.require_map()
    rock_mi = dark_rock_mi()
    removed = W.clear_prefix(PREFIX + "RockISM_")
    groups = {}
    for e in json.load(open(DRESS_FILE))["ism"]:
        groups.setdefault(e["mesh"], []).append(unreal.Transform(
            unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]),
            unreal.Vector(e["scale"], e["scale"], e["scale"])))
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for mesh_path, items in sorted(groups.items()):
        mesh = unreal.load_asset(mesh_path)
        if mesh is None:
            log("missing rock mesh " + mesh_path)
            continue
        host = _rock_host("%sRockISM_%s" % (PREFIX, mesh_path.rsplit("_", 2)[-2] + "_" + mesh_path.rsplit("_", 1)[-1]),
                          FOLDER + "Rocks")
        root = sds.k2_gather_subobject_data_for_instance(host)[0]
        handle, _ = sds.add_new_subobject(unreal.AddNewSubobjectParams(
            parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent))
        comp = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
        comp.set_static_mesh(mesh)
        for slot in range(mesh.get_num_sections(0)):
            comp.set_material(slot, rock_mi)
        comp.set_mobility(unreal.ComponentMobility.STATIC)
        # rocks block units and cut the navmesh: scree on walkable ground must not be ghosted through
        comp.set_collision_profile_name("BlockAll")
        comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
        comp.set_editor_property("can_ever_affect_navigation", True)
        comp.add_instances(items, False, True)
    log("rocks: removed %d, %d meshes, %d instances" % (removed, len(groups), sum(len(v) for v in groups.values())))


def step_props():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Dress_")
    placed, missing = 0, set()
    for e in json.load(open(DRESS_FILE))["actors"]:
        if not unreal.EditorAssetLibrary.does_asset_exist(e["bp"]):
            missing.add(e["bp"])
            continue
        actor = spawn_asset(e["bp"], unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]))
        if e["scale"] != [1.0, 1.0, 1.0]:
            actor.set_actor_scale3d(unreal.Vector(*e["scale"]))
        actor.set_actor_label(PREFIX + "Dress_" + e["label"])
        actor.set_folder_path(FOLDER + "Dressing/" + e["folder"])
        placed += 1
    log("props: removed %d, placed %d, missing %s" % (removed, placed, sorted(missing)))


def step_horizon():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Horizon_")
    placed = 0
    for e in json.load(open(DRESS_FILE)).get("horizon", []):
        mesh = unreal.load_asset(e["mesh"])
        if mesh is None:
            log("missing horizon mesh " + e["mesh"])
            continue
        box = mesh.get_bounding_box()
        k = e["height_cm"] / max(1.0, box.max.z - box.min.z)
        actor = spawn_asset(e["mesh"], unreal.Vector(e["x"], e["y"], -box.min.z * k - 300.0), unreal.Rotator(0.0, 0.0, e["yaw"]))
        actor.set_actor_scale3d(unreal.Vector(k, k, k))
        comp = actor.static_mesh_component
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
        comp.set_editor_property("cast_shadow", False)
        actor.set_actor_label(PREFIX + e["label"])
        actor.set_folder_path(FOLDER + "Horizon")
        placed += 1
    log("horizon: removed %d, placed %d" % (removed, placed))


DECAL_FOLDER = "/Game/RTS_Survival/Maps/Skirmish/SK_Leitungsbruch/Decals"
# r5: the pack's decals (parent M_Decal_Standard) lerp roughness 0..1 and metallic 0..1 from their textures; map-local
# children make them matte dirt (no sky sheen), the shared pack stays untouched
DECAL_MATTE = {"RoughnessLerpA": 0.9, "RoughnessLerpB": 1.0, "MetallicLerpA": 0.0, "MetallicLerpB": 0.0, "Specular": 0.1,
               "BaseColour_Brightness": 0.6, "OpacityLerpB": 0.8}   # r6 (art): softer than shadows
# r6b: the stains along the pipes (Scorch_04 only) stay darker, or the lines lose their read (contrast 1.00)
DECAL_TUNE = {"MI_Decal_Scorch_04": {"BaseColour_Brightness": 0.42, "OpacityLerpB": 0.92},
              "MI_Decal_Scorch_04_b": {"BaseColour_Brightness": 0.42, "OpacityLerpB": 0.92}}


def local_decal_mi(src_path):
    name = "MI_LB_" + src_path.rsplit("/", 1)[1].replace("MI_Decal_", "Decal_")
    mi = unreal.load_asset(DECAL_FOLDER + "/" + name)
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, DECAL_FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    src = unreal.load_asset(src_path)
    if src is None:
        return None
    mi.set_editor_property("parent", src)
    lib = unreal.MaterialEditingLibrary
    for k, v in dict(DECAL_MATTE, **DECAL_TUNE.get(src_path.rsplit("/", 1)[1], {})).items():
        lib.set_material_instance_scalar_parameter_value(mi, k, v)
    lib.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    return mi


def step_decals():
    """r4: ground decals from LB_dress.json "decals" (Crater_Decals pack): pipe spill streaks, gap bursts, craters, the
    dark pump slab. Thin boxes (depth ~1.3 m) so units walking through take little of the projection."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Decal_")
    mats, placed = {}, 0
    for i, e in enumerate(json.load(open(DRESS_FILE)).get("decals", [])):
        if e["mat"] not in mats:
            mats[e["mat"]] = local_decal_mi(e["mat"])
        if mats[e["mat"]] is None:
            continue
        actor = actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"]),
                                                    unreal.Rotator(0.0, -90.0, e["yaw"]))
        actor.decal.set_decal_material(mats[e["mat"]])
        actor.decal.set_editor_property("decal_size", unreal.Vector(e["depth"], e["hy"], e["hx"]))
        actor.set_actor_label("%sDecal_%03d" % (PREFIX, i))
        actor.set_folder_path(FOLDER + "Decals")
        placed += 1
    log("decals: removed %d, placed %d, missing %s" % (removed, placed, sorted(k for k, v in mats.items() if v is None)))


def step_dress():
    step_rocks()
    step_props()
    step_horizon()
    step_decals()
    log("dress done")


def export_asbuilt():
    """Actor positions, bounds and spline points for MapDesigner/Skirmish/Leitungsbruch/lb_asbuilt_render.py."""
    out = []
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        lab = a.get_actor_label()
        cls = a.get_class().get_name()
        if not (lab.startswith(PREFIX) or "Skirmish" in cls or "playerstart" in cls.lower()):
            continue
        o, e = a.get_actor_bounds(False)
        loc, rot = a.get_actor_location(), a.get_actor_rotation()
        d = dict(label=lab, cls=cls, folder=str(a.get_folder_path()), x=loc.x, y=loc.y, z=loc.z, yaw=rot.yaw,
                 bx=o.x, by=o.y, ex=e.x, ey=e.y, ez=e.z)
        rc = a.get_component_by_class(unreal.ResourceComponent) if "Resource" in cls else None
        if rc:
            d["amount"] = rc.get_editor_property("total_amount")
        sp = a.get_component_by_class(unreal.SplineComponent) if "Spline" in cls else None
        if sp:
            d["pts"] = [[p.x, p.y] for p in (sp.get_location_at_spline_point(i, unreal.SplineCoordinateSpace.WORLD)
                                             for i in range(sp.get_number_of_spline_points()))]
        out.append(d)
    json.dump(out, open(SAVED + "asbuilt.json", "w"), indent=0)
    # r4 (tech): the rock instances themselves (the HISM hosts alone told nothing), and a snapshot of the inputs this
    # build was made from, so later generator runs cannot make the evidence disagree with the map
    rocks = []
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        if not a.get_actor_label().startswith(PREFIX + "RockISM_"):
            continue
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = comp.static_mesh.get_name() if comp.static_mesh else ""
            for i in range(comp.get_instance_count()):
                t = comp.get_instance_transform(i, True)
                rocks.append([mesh, round(t.translation.x), round(t.translation.y), round(t.translation.z),
                              round(t.rotation.rotator().yaw, 1), round(t.scale3d.x, 2)])
    json.dump(rocks, open(SAVED + "asbuilt_rocks.json", "w"))
    import shutil
    import time
    snap = SAVED + "build/"
    os.makedirs(snap, exist_ok=True)
    stamp = time.strftime("%Y%m%d_%H%M%S")
    for src in (DRESS_FILE, SAVED + "terrain/LB_layout.json"):
        shutil.copy(src, snap + os.path.basename(src))
    open(snap + "build_id.txt", "w").write(stamp)
    log("asbuilt: %d actors, %d rock instances, build %s" % (len(out), len(rocks), stamp))


def step_navdata():
    """r4 (tech) asked for a higher A* node cap on this cluttered map. DefaultMaxSearchNodes is a config-only property
    of ARecastNavMesh (DefaultEngine.ini, 2048 for every map), not settable per map: report it only. Raising it is a
    project-wide call for the owner; squad moves already request partial paths."""
    log("navdata: DefaultMaxSearchNodes is project config (DefaultEngine.ini), not per map; left at the project value")


def step_bakes():
    """r4 (tech): the ground-surface map (track smoke looks) and the sand mask (ambient dust) are per-map bakes."""
    world = W.world()
    for cmd in ("RTS.GroundSurface.BakeSurfaceMap", "RTS.AmbientFx.BakeSandMask"):
        unreal.SystemLibrary.execute_console_command(world, cmd)
        log("bake: %s" % cmd)


def step_rebuild(landscape=True):
    """One critique-round pass after regenerating layout/terrain/dressing: everything but the template copy and lighting.
    Follow with _defer = lb.W.rebuild_nav_and_save()."""
    W.require_map()
    W.LAYOUT = None
    W.load_layout()
    L()
    if landscape:
        W.step_landscape()
        no_baked_collision()
    step_lighting()
    step_landscape_look()
    step_gameplay()
    step_dress()
    step_navdata()
    step_bakes()
    export_asbuilt()
    log("rebuild done")


# ======================================================================================================== checks
def readback():
    """Re-read the gameplay actors from the level (after a save + reload)."""
    out = {}
    for actor in W.all_actors():
        label = actor.get_actor_label()
        if label.startswith(PREFIX + "SkirmishAI"):
            out[label] = {"player": actor.get_editor_property("controlled_player"),
                          "personality": str(actor.get_editor_property("personality")),
                          "focus": str(actor.get_editor_property("build_focus")),
                          "loc": str(actor.get_actor_location())}
        elif label.startswith(PREFIX + "Pipe_"):
            spline = actor.get_component_by_class(unreal.SplineComponent)
            area = actor.get_editor_property("PieceNavArea")
            out[label] = {"points": spline.get_number_of_spline_points(), "nav_area": area.get_name() if area else None}
        elif label.startswith(PREFIX + "Cap_Kran") or label.startswith(PREFIX + "Cap_kran"):
            st = actor.get_editor_property("supply_point_settings")
            out[label] = {"owner": st.get_editor_property("initial_owning_player"),
                          "enemy_can_capture": st.get_editor_property("enemy_can_capture")}
    log("readback %s" % json.dumps(out, indent=0))
    return out
