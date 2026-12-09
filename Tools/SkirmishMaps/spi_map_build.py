"""In-editor build of SK_Spreeinsel, the 1v1 Berlin skirmish map (owner pick A, 2026-12-08).

Design: MapDesigner/Skirmish/Berlin/sk_berlin_A.layout.json (+ README round 2). Terrain and dressing:
Source/Tools/SkirmishMaps/spi_terrain_gen.py -> Saved/SkirmishMaps/Spreeinsel/terrain. Runs inside a throwaway
editor driven by spi_editor_server.py / spi_cmd.py:

    import importlib, sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import spi_map_build as S; importlib.reload(S)
    S.step_base()          # template copy, strip, Berlin landscape, level actors, Ger_Berlin light
    S.step_gameplay()      # skirmish AI (north, player 2), resources, captures, player start
    S.step_dress()         # canal, rails, ruins, church + Friedhof, mine, actors, decals
    _defer = S.W.rebuild_nav_and_save()

Generic steps come from wismut_map_build (retargeted globals) and copies of lb_map_build (skirmish) and
bku_map_build (Berlin canal and ruin kit). Those two are copied, not imported: importing them retargets W at their
own maps. Every placed actor has the SPI_ label prefix and sits under the outliner folder Spreeinsel/.
The map is an exact 180 degree turn: north twins sit at (-x, -y) with yaw + 180.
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

SAVED = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/"
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Spreeinsel"
DATA = MAP_PATH + "/"                      # owner rule: the map's data assets in a folder named like the map
PREFIX, FOLDER = "SPI_", "Spreeinsel/"
LS = "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/"
W.MAP_PATH = MAP_PATH
W.LAYOUT_FILE = SAVED + "terrain/SPI_layout.json"
W.SHOTS = SAVED + "shots/"
W.LANDSCAPE_LABEL = PREFIX + "Landscape"
W.LANDSCAPE_MATERIAL = LS + "MI_RTS_Landscape_Berlin"
W.LAYER_INFOS = {name: LS + "DATA/%s_LayerInfo" % name for name in
                 ("BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud")}
W.PREFIX, W.FOLDER = PREFIX, FOLDER
W.Z_LOW, W.Z_HIGH = -800.0, 2400.0
W.NAV_LOW, W.NAV_HIGH = -700.0, 1800.0
W.LAYOUT = {}
W.HEIGHTS = None
AI_PLAYER = 2
REPORT = []
DRESS_FILE = SAVED + "terrain/SPI_dress.json"
KIT_PROBE = "D:/UE5Projects/RTS_Survival/Saved/Berlin/logs/probe_kit.json"

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
RUIN_KIT = ENV + "Berlin/RuinKit/"
CH = ENV + "Berlin/Church/"
WATER_MI = "/Game/RTS_Survival/Materials/water/JungleWater/MI_Water_Shore"
RAIL_MESH = "/Game/RTS_Survival/Meshes/Civilian/Rails/SM_RTS_Railway_Track_01"
TANK_BLOCKER = "/Game/RTS_Survival/Blueprints/Nav/BlockingActors/BP_NavBlocker_VolumeBlockTanks"
LF = "/Game/RTS_Survival/Materials/Sky/M_LF_BerlinSmokePall"
CAPTURES = {"bunker": ENV + "CaptureObjects/Bunkers/BP_CaptureBunker_37MM",
            "dom": ENV + "CaptureObjects/GerPits/BP_CaptureGerPit_Flak88"}
RUBBLE_TINTS = ((0.74, 0.73, 0.72, 1.30, 0.45), (0.80, 0.77, 0.73, 1.10, 0.25),     # r1: heaps read pale
                (0.66, 0.64, 0.62, 1.40, 0.60), (0.78, 0.75, 0.70, 1.00, 0.30))
FOOT_TINTS = ((0.95, 0.95, 0.95, 0.80, 0.20), (0.85, 0.86, 0.87, 0.90, 0.35),
              (1.00, 0.97, 0.92, 0.70, 0.15), (0.80, 0.79, 0.78, 1.00, 0.45))
STONE_CPD = (0.66, 0.63, 0.56, 0.7)

# resource fields: id stem -> [(along, across) cm, Blueprint]. "across" runs perpendicular to the line from the node to
# its own HQ, so a refinery the AI puts ~18 m toward its HQ never lands on its own crystals (lb r9).
RADIXITE = {
    "home_rdx": [((0, 0), "Resource_Radixite_Crystal_Large"), ((0, 1450), "Resource_Radixite_Crystal"),
                 ((0, -1450), "Resource_Radixite_Crystal")],
    # r1 (critique 7): Crater0 showed as a bare yellow ring in the editor: plain crystals on the painted glass craters
    "crater_rdx": [((0, 0), "Resource_Radixite_Crystal_Large"), ((0, 1500), "Resource_Radixite_Crystal_LargePoint")],
    # r2: the twin crystal sits on the Dom side of the node (on the far side it stood in the promenade)
    "glasherz": [((0, 0), "Resource_Radixite_Crystal_LargeWithGrowth"), ((0, -1450), "Resource_Radixite_Crystal")],
    "island_rdx": [((0, 0), "Resource_Radixite_Crystal_Large"), ((0, 1400), "Resource_Radixite_Crystal")],
    "mine_rdx_a": [((0, 0), "Resource_Radixite_Crystal_Large")],
    "mine_rdx_b": [((0, 0), "Resource_Radixite_Crystal_LargePoint")],
}
METAL = {
    "home_metal": [((0, 0), "Resource_Metal_BrokenWaterTank"), ((0, 1200), "Resource_Metal_Barrels")],
    # r1 (critique 6): the Rails node read as blue-chrome girders
    "tram_metal": [((0, 0), "Resource_Metal_BrokenWaterTank"), ((0, 1300), "Resource_Metal_Barrels")],
    "mine_metal": [((0, 0), "Resource_Metal_Barrels"), ((0, -1300), "Resource_Metal_Barrels")],
    "quay_metal": [((0, 0), "Resource_Metal_BrokenWaterTank")],
}


def log(text):
    REPORT.append(str(text))
    W.log("SPI " + str(text))


def L():
    if not W.LAYOUT:
        W.load_layout()
    feats = W.LAYOUT["features"]
    if not any(f["id"] == "hq" for f in feats):
        start = dict(next(f for f in feats if f["id"] == "hq_s"))
        start["id"] = "hq"                 # wismut's step_fit_level_actors puts the player start on feature "hq"
        feats.append(start)
    return W.LAYOUT


def feat(fid):
    L()
    return W.feature(fid)


def xy(fid):
    return feat(fid)["points"][0]


def gz(x, y):
    return W.ground_z(x, y)


class _NullRhiSpawn:
    """r7: under -nullrhi the editor actor subsystem's spawn_actor_from_* crashes (viewport hit proxies); World->
    SpawnActor (MissionMapTestLibrary.map_test_spawn_actor) is safe. Everything else goes to the real subsystem."""

    def __init__(self, real):
        self.real = real

    def __getattr__(self, name):
        return getattr(self.real, name)

    def spawn_actor_from_class(self, cls, location, rotation=None):
        rot = rotation or unreal.Rotator(0.0, 0.0, 0.0)
        a = unreal.MissionMapTestLibrary.map_test_spawn_actor(W.world(), cls, location, rot)
        if a is not None:
            a.set_actor_location(location, False, True)
            a.set_actor_rotation(rot, True)
        return a

    def spawn_actor_from_object(self, obj, location, rotation=None):
        cls = obj.generated_class() if isinstance(obj, unreal.Blueprint) else obj
        return self.spawn_actor_from_class(cls, location, rotation)


def nullrhi():
    return "-nullrhi" in unreal.SystemLibrary.get_command_line().lower()


def actors_sub():
    real = W.actors_sub()
    return _NullRhiSpawn(real) if nullrhi() else real


def side(fid):
    return -1.0 if fid.endswith("_n") else 1.0


def stem(fid):
    return fid.rsplit("_", 1)[0] if fid.endswith(("_s", "_n")) else fid


_ASSETS = {}


def spawn_asset(asset, location, rotation=None):
    """Spawn a Blueprint from its asset (UActorFactoryBlueprint): spawning by class falls back to the viewport
    placement transform when no factory takes the class (lb_map_build)."""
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
    for name in names:
        try:
            obj.set_editor_property(name, value)
            return name
        except Exception:
            continue
    raise RuntimeError("no property %s on %s" % (names, obj.get_name()))


def kit_mesh(name):
    if not hasattr(kit_mesh, "paths"):
        kit_mesh.paths = {p.rsplit("/", 1)[1]: p for p in json.load(open(KIT_PROBE))["meshes"]}
    return unreal.load_asset(kit_mesh.paths[name].split(".")[0])


def set_cpd(comp, values):
    for index, value in enumerate(values):
        comp.set_default_custom_primitive_data_float(index, float(value))


def instance_actor(label, folder, mesh, transforms, collision=False, material=None, cpd=None):
    actor = actors_sub().spawn_actor_from_class(unreal.Actor, unreal.Vector(0.0, 0.0, 0.0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(actor)[0]
    handle, _ = sds.add_new_subobject(unreal.AddNewSubobjectParams(
        parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent))
    comp = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
    comp.set_static_mesh(mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    if material is not None:
        for slot in range(max(1, comp.get_num_materials())):
            comp.set_material(slot, material)
    if not collision:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
    if cpd is not None:
        set_cpd(comp, cpd)
    comp.add_instances(transforms, False, True)
    return actor


# ======================================================================================================== base
def no_baked_collision():
    count = 0
    for actor in W.all_actors():
        if isinstance(actor, unreal.LandscapeProxy):
            actor.set_editor_property("bake_material_position_offset_into_collision", False)
            count += 1
    return count


def step_duplicate():
    """Open the template, switch off baked collision in memory, save it AS the new map (lb_map_build)."""
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
        no_baked_collision()
    else:
        unreal.EditorLoadingAndSavingUtils.load_map(W.TEMPLATE_MAP)
        n = no_baked_collision()
        assert W.MAP_PATH == MAP_PATH
        ok = unreal.EditorLoadingAndSavingUtils.save_map(W.world(), MAP_PATH)
        log("template saved as %s: %s (%d landscapes unbaked)" % (MAP_PATH, ok, n))
        unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
        no_baked_collision()
    W.require_map()


def step_lighting():
    """Ger_Berlin's ash-grey overcast daylight (bku_map_build.step_lighting + bku_polish.step_post)."""
    W.require_map()
    report = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name in ("SkyAtmosphere", "ExponentialHeightFog", "VolumetricCloud"):
            actors_sub().destroy_actor(actor)
            report.append(name + " removed")
        elif name == "DirectionalLight":
            comp = actor.light_component
            comp.set_intensity(3.4)
            comp.set_light_color(unreal.LinearColor(0.97, 0.976, 1.0, 1.0))
            comp.set_editor_property("atmosphere_sun_light", True)
            comp.set_editor_property("cast_shadows", True)
            comp.set_editor_property("use_temperature", True)
            comp.set_editor_property("temperature", 6500.0)
            mat = unreal.load_asset(LF)
            if mat is not None:
                comp.set_light_function_material(mat)
                comp.set_light_function_fade_distance(150000.0)
                comp.set_editor_property("disabled_brightness", 1.0)
            actor.set_actor_rotation(unreal.Rotator(0.0, -48.0, -120.0), False)
            report.append("sun")
        elif name == "SkyLight":
            comp = actor.light_component
            comp.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
            comp.set_intensity(1.15)
            comp.set_light_color(unreal.LinearColor(0.88, 0.92, 1.0, 1.0))
            comp.recapture_sky()
            report.append("sky")
        elif name == "PostProcessVolume":
            s = actor.settings
            vals = {"auto_exposure_min_brightness": 0.7, "auto_exposure_max_brightness": 1.0,
                    "auto_exposure_speed_up": 3.0, "vignette_intensity": 0.5, "bloom_intensity": 1.0,
                    "ambient_occlusion_intensity": 0.5, "white_temp": 6900.0,
                    "auto_exposure_bias": -0.08}         # r2 critique 12 (washed out); r3: -0.3 read gloomy
            for k, v in vals.items():
                s.set_editor_property("override_" + k, True)
                s.set_editor_property(k, v)
            s.set_editor_property("override_color_saturation", True)
            s.set_editor_property("color_saturation", unreal.Vector4(0.86, 0.86, 0.86, 1.0))
            actor.set_editor_property("settings", s)
            actor.set_editor_property("unbound", True)
            report.append("post")
    log("lighting %s" % report)


def step_player_start():
    x, y = xy("hq_s")
    for actor in W.all_actors():
        if isinstance(actor, unreal.PlayerStart) or actor.get_class().get_name().lower() == "rts_playerstart_c":
            actor.set_actor_location(unreal.Vector(x, y, gz(x, y) + 100.0), False, False)
            actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)     # the south HQ looks north
    log("player start at (%d, %d)" % (x, y))


def step_base():
    L()
    step_duplicate()
    L()
    W.step_strip()
    W.step_landscape()
    no_baked_collision()
    W.step_fit_level_actors()
    step_player_start()
    step_lighting()
    log("base done")


# ======================================================================================================== gameplay
AI_BP = DATA + "BP_SPI_SkirmishAI"


def skirmish_ai_class():
    if not unreal.EditorAssetLibrary.does_asset_exist(AI_BP):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.SkirmishEnemyController)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(AI_BP.rsplit("/", 1)[1], DATA.rstrip("/"), None,
                                                                     factory)
        unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
        log("created " + AI_BP)
    return unreal.EditorAssetLibrary.load_blueprint_class(AI_BP)


def step_controller():
    """The template's mission enemy controller out, a skirmish AI on the north HQ (player 2) in."""
    W.require_map()
    removed = []
    for actor in W.all_actors():
        name = actor.get_class().get_name()
        if name in ("RTS_BP_EnemyController_C", "SkirmishEnemyController", "BP_SPI_SkirmishAI_C") or \
                actor.get_actor_label().startswith(PREFIX + "SkirmishAI"):
            removed.append(actor.get_actor_label())
            actors_sub().destroy_actor(actor)
    x, y = xy("hq_n")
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


def node_spots(f):
    """World spots + Blueprints of a resource feature's nodes (the north twin is the south field turned round)."""
    st = stem(f["id"])
    table = RADIXITE if f["raw"].get("resource") == "radixite" else METAL
    nodes = table[st]
    sg = side(f["id"])
    sx, sy = xy(f["id"]) if sg > 0 else xy(f["id"][:-2] + "_s")
    hx, hy = xy("hq_s")
    ax, ay = hx - sx, hy - sy
    n = math.hypot(ax, ay) or 1.0
    ax, ay = ax / n, ay / n                    # along: toward the own HQ
    cx, cy = -ay, ax                           # across
    rng = random.Random("res:" + st)
    out = []
    for i, ((u, v), bp) in enumerate(nodes):
        px, py = sx + u * ax + v * cx, sy + u * ay + v * cy
        yaw = rng.uniform(0, 360)
        if sg < 0:
            px, py, yaw = -px, -py, yaw + 180.0
        out.append((px, py, yaw % 360.0, bp))
    return out


def step_resources():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Res_")
    placed = []
    for f in L()["features"]:
        if f["kind"] != "resource" or f["id"] == "hq":
            continue
        kind = "Radixite" if f["raw"].get("resource") == "radixite" else "Metal"
        for i, (x, y, yaw, bp) in enumerate(node_spots(f)):
            a = spawn_bp(RES + kind + "/" + bp, "Res_%s_%d" % (f["id"], i), x, y, yaw, "Resources/" + kind)
            placed.append(a.get_actor_label())
    log("resources: removed %d, placed %d" % (removed, len(placed)))
    return placed


def capture_yaw(fid):
    if stem(fid) == "bunker":
        bx, by = xy("bunker_s")
        rx, ry = xy("bridge_rail_s")
        yaw = math.degrees(math.atan2(ry - by, rx - bx))       # the 37 mm looks at its own rail bridge
        return yaw if fid.endswith("_s") else yaw + 180.0
    return 0.0


def step_captures():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Cap_")
    placed = []
    for f in L()["features"]:
        if f["kind"] != "capture":
            continue
        asset = CAPTURES["dom" if f["id"] == "dom_capture" else "bunker"]
        x, y = f["points"][0]
        actor = spawn_bp(asset, "Cap_" + f["id"], x, y, capture_yaw(f["id"]), "Capture")
        placed.append(actor.get_actor_label())
    log("captures: removed %d, placed %s" % (removed, placed))
    return placed


def step_gameplay():
    step_player_start()
    step_controller()
    step_resources()
    step_captures()
    log("gameplay done")


# ======================================================================================================== canal
def local_mi(name, parent, vectors=None, scalars=None):
    path = DATA + name
    mel = unreal.MaterialEditingLibrary
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DATA.rstrip("/"),
                                                                    unreal.MaterialInstanceConstant,
                                                                    unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, unreal.load_asset(parent))
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    return mi


def local_concrete(name, darken):
    return local_mi(name, RUIN_KIT + "MI_Berlin_Ruin_Concrete",
                    vectors={"Paint Color": (0.2 * darken, 0.195 * darken, 0.18 * darken, 1.0),
                             "Bare Concrete": (0.33 * darken, 0.33 * darken, 0.31 * darken, 1.0)})


def local_water():
    """Murky 1945 canal water: darker grey-green, no contact foam, half specular (bku_map_build.local_water)."""
    name = "MI_SPI_CanalWater"
    path = DATA + name
    mel = unreal.MaterialEditingLibrary
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mi is None:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DATA.rstrip("/"),
                                                                    unreal.MaterialInstanceConstant,
                                                                    unreal.MaterialInstanceConstantFactoryNew())
    parent = unreal.load_asset(WATER_MI)
    mel.set_material_instance_parent(mi, parent)
    for pname in mel.get_vector_parameter_names(parent):
        n = str(pname).lower()
        if any(k in n for k in ("color", "colour", "albedo", "deep", "shallow", "tint")):
            v = mel.get_material_instance_vector_parameter_value(parent, pname)
            g = (v.r + v.g + v.b) / 3.0
            mel.set_material_instance_vector_parameter_value(mi, pname, unreal.LinearColor(
                min(1.0, (0.55 * v.r + 0.45 * g) * 2.0), min(1.0, (0.55 * v.g + 0.45 * g) * 2.2),
                min(1.0, (0.55 * v.b + 0.45 * g) * 1.85), v.a))
    for pname in mel.get_scalar_parameter_names(parent):
        n = str(pname).lower()
        if "foam" in n or "spec" in n:
            v = mel.get_material_instance_scalar_parameter_value(parent, pname)
            mel.set_material_instance_scalar_parameter_value(mi, pname, 0.0 if "foam" in n else v * 0.5)
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
    return mi


def polyline_s(pts):
    s = [0.0]
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        s.append(s[-1] + math.hypot(bx - ax, by - ay))
    return s


def point_at(pts, s_want):
    s = polyline_s(pts)
    s_want = max(0.0, min(s[-1], s_want))
    for i in range(len(pts) - 1):
        if s[i + 1] >= s_want:
            t = (s_want - s[i]) / max(1e-6, s[i + 1] - s[i])
            return (pts[i][0] + t * (pts[i + 1][0] - pts[i][0]), pts[i][1] + t * (pts[i + 1][1] - pts[i][1]))
    return tuple(pts[-1])


SETT_MI = "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane/MI_GroundPath_BerlinSett"


def step_canal():
    """Water (non-overlapping rectangles), DBK concrete quay walls along every bank run, the six crossings: concrete
    decks (no collision; the earth dam under them is the ground), parapets (block), dam facings, and a tank blocker on
    both footbridges (infantry only)."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Canal_")
    c = L()["canal"]
    plane = unreal.load_asset("/Engine/BasicShapes/Plane")
    water = []          # r1 (critique 11): long strips stretched the water's UVs: cut every rectangle into ~8 m tiles
    for cx, cy, sx, sy in c["water_rects"]:
        nx_, ny_ = max(1, int(round(sx / 800.0))), max(1, int(round(sy / 800.0)))
        tx, ty = sx / nx_, sy / ny_
        for i in range(nx_):
            for j in range(ny_):
                water.append(unreal.Transform(
                    unreal.Vector(cx - sx / 2.0 + tx * (i + 0.5), cy - sy / 2.0 + ty * (j + 0.5), c["water_z"]),
                    unreal.Rotator(0.0, 0.0, 0.0), unreal.Vector(tx / 100.0, ty / 100.0, 1.0)))
    instance_actor(PREFIX + "Canal_Water", FOLDER + "Canal", plane, water, material=local_water())
    # quay walls: DBK_Concete_Wall_Full (300 along X, local Y -20..0, 300 high) thickened to 160 cm so the block covers
    # the steep face (11 m .. 9.6 m off the axis); its top is the coping, 12 cm proud of the bank
    wall = kit_mesh("DBK_Concete_Wall_Full")
    walls, caps = [], []
    thick = 160.0
    for run in c["quay_runs"]:
        pts = [tuple(p) for p in run["pts"]]
        if run["water_left"]:
            pts = pts[::-1]                    # walk with the water on the right: local +Y points away from it
        total = polyline_s(pts)[-1]
        k = 0.0
        while k < total - 20.0:
            seg = min(300.0, total - k)
            a, b = point_at(pts, k), point_at(pts, k + seg)
            yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
            ny = (-math.sin(math.radians(yaw)), math.cos(math.radians(yaw)))
            # origin on the run line: the body spans local Y -thick..0, i.e. into the water side
            ox, oy = a[0], a[1]
            top = max(gz(a[0] + ny[0] * 150.0, a[1] + ny[1] * 150.0), gz(b[0] + ny[0] * 150.0, b[1] + ny[1] * 150.0))
            walls.append(unreal.Transform(unreal.Vector(ox, oy, top + 12.0 - 300.0), unreal.Rotator(0.0, 0.0, yaw),
                                          unreal.Vector(seg / 300.0, thick / 20.0, 1.0)))
            for row in range(int(thick / 20.0)):
                cx_, cy_ = ox - ny[0] * 20.0 * row, oy - ny[1] * 20.0 * row
                if row % 2:
                    tx_, ty_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                    caps.append(unreal.Transform(unreal.Vector(cx_ + tx_ * seg - ny[0] * 20.0,
                                                               cy_ + ty_ * seg - ny[1] * 20.0, top),
                                                 unreal.Rotator(0.0, 0.0, yaw + 180.0), unreal.Vector(seg / 300.0, 1.0, 0.3)))
                else:
                    caps.append(unreal.Transform(unreal.Vector(cx_, cy_, top), unreal.Rotator(0.0, 0.0, yaw),
                                                 unreal.Vector(seg / 300.0, 1.0, 0.3)))
            k += seg - 2.0
    quay_mi = local_concrete("MI_SPI_QuayConcrete", 0.5)
    instance_actor(PREFIX + "Canal_QuayWalls", FOLDER + "Canal", wall, walls, material=quay_mi)
    instance_actor(PREFIX + "Canal_QuayCoping", FOLDER + "Canal", kit_mesh("DBK_Concrete_Wall_Top"), caps,
                   material=quay_mi)
    floor = kit_mesh("DBK_Concete_Floor_Full")
    top_mesh = kit_mesh("DBK_Concrete_Wall_Top")
    concrete = unreal.load_asset(RUIN_KIT + "MI_Berlin_Ruin_Concrete")
    deck_t, para_t, face_t = [], [], []
    girder_t, gface_t = [], []          # r2 (critique 2): the rail crossings are steel plate-girder spans
    blockers = []
    for fid, d in L()["dams"].items():
        cx, cy = d["centre"]
        dx, dy = d["dir"]
        yaw = math.degrees(math.atan2(dy, dx))
        half_w = d["half_width_cm"]
        lo, hi = d["span"]

        def at(lx, ly):
            return cx + lx * dx - ly * dy, cy + lx * dy + ly * dx

        # deck: one rectangle in the bridge frame, 3 m onto both banks
        n_wide = max(1, int(math.ceil((2 * half_w - 40.0) / 300.0)))
        sx = (2 * half_w - 40.0) / (n_wide * 300.0)
        d0, d1 = lo - 300.0, hi + 300.0
        n_long = int(math.ceil((d1 - d0) / 300.0))
        sl = (d1 - d0) / (n_long * 300.0)
        if d["kind"] != "rail":
            for j in range(n_wide):
                ly0 = -(half_w - 20.0) + j * 300.0 * sx
                for i in range(n_long):
                    px, py = at(d0 + i * 300.0 * sl, ly0)
                    deck_t.append(unreal.Transform(unreal.Vector(px, py, -14.0), unreal.Rotator(0.0, 0.0, yaw),
                                                   unreal.Vector(sl, sx, 0.9)))
        rail = d["kind"] == "rail"
        for sd in (-1, 1):
            ly = sd * (half_w - 10.0)
            lx = lo - 150.0
            while lx < hi + 150.0 - 150.0:
                px, py = at(lx, ly)
                # Wall_Top spans local Y -20..0: on the -Y side turn it so its body stays on the dam
                (girder_t if rail else para_t).append(unreal.Transform(
                    unreal.Vector(px, py, 0.0), unreal.Rotator(0.0, 0.0, yaw if sd > 0 else yaw + 180.0),
                    unreal.Vector(1.0, 1.6 if rail else 1.3, 5.0 if rail else 3.0)))   # r4: taller (read as fences)
                lx += 300.0
            ly2 = sd * (half_w + 10.0)
            lx = lo - 100.0
            while lx < hi + 100.0:
                px, py = at(lx, ly2)
                (gface_t if rail else face_t).append(unreal.Transform(
                    unreal.Vector(px, py, -300.0), unreal.Rotator(0.0, 0.0, yaw), unreal.Vector(1.0, 1.0, 1.0)))
                lx += 298.0
        if d["kind"] == "foot":
            blockers.append((fid, cx, cy, yaw, half_w, hi - lo))
    # r4: the lane sett MI on 3 m deck tiles striped like a zebra crossing (its kerbs repeat per tile): concrete
    instance_actor(PREFIX + "Canal_Deck", FOLDER + "Canal", floor, deck_t,
                   material=local_concrete("MI_SPI_BridgeDeck", 0.38))
    instance_actor(PREFIX + "Canal_Parapets", FOLDER + "Canal", top_mesh, para_t, collision=True, material=concrete)
    instance_actor(PREFIX + "Canal_DamFacings", FOLDER + "Canal", wall, face_t, material=concrete)
    steel = local_mi("MI_SPI_GirderSteel", RUIN_KIT + "MI_Berlin_Ruin_Concrete",
                     vectors={"Paint Color": (0.055, 0.055, 0.06, 1.0), "Bare Concrete": (0.085, 0.08, 0.078, 1.0)})  # r4: steel grey
    instance_actor(PREFIX + "Canal_RailGirders", FOLDER + "Canal", top_mesh, girder_t, collision=True, material=steel)
    instance_actor(PREFIX + "Canal_RailGirderWebs", FOLDER + "Canal", wall, gface_t, material=steel)
    for fid, cx, cy, yaw, half_w, span in blockers:
        actor = spawn_asset(TANK_BLOCKER, unreal.Vector(cx, cy, 100.0), unreal.Rotator(0.0, 0.0, yaw))
        actor.set_actor_scale3d(unreal.Vector((span + 1200.0) / 64.0, (2 * half_w + 200.0) / 64.0, 8.0))
        actor.set_actor_label(PREFIX + "Canal_FootTankBlocker_" + fid)
        actor.set_folder_path(FOLDER + "Nav")
    log("canal: removed %d, %d water rects, %d quay modules, %d deck tiles, %d parapets, %d facings, %d blockers" % (
        removed, len(water), len(walls), len(deck_t), len(para_t), len(face_t), len(blockers)))


def step_rails():
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Rails")
    mesh = unreal.load_asset(RAIL_MESH)
    box = mesh.get_bounding_box()
    size = (box.max.x - box.min.x, box.max.y - box.min.y)
    along_x = size[0] >= size[1]
    length = max(size)
    centre = ((box.max.x + box.min.x) / 2.0, (box.max.y + box.min.y) / 2.0)
    lim = L()["landscape"]["size_x"] / 2.0 - 300.0
    transforms = []
    lines = list(L()["rail_lines"]) + list(L()["mine_rails"]) + list(L()["depot_tracks"])
    for line in lines:
        pts = [tuple(p) for p in line]
        total = polyline_s(pts)[-1]
        s = 0.0
        while s < total:
            a, b = point_at(pts, s), point_at(pts, min(total, s + length))
            s += length * 0.985
            tx, ty = b[0] - a[0], b[1] - a[1]
            if math.hypot(tx, ty) < length * 0.5:
                continue
            mid = (a[0] + tx / 2.0, a[1] + ty / 2.0)
            if abs(mid[0]) > lim or abs(mid[1]) > lim:
                continue
            yaw = math.degrees(math.atan2(ty, tx)) + (0.0 if along_x else -90.0)
            rad = math.radians(yaw)
            ox = centre[0] * math.cos(rad) - centre[1] * math.sin(rad)
            oy = centre[0] * math.sin(rad) + centre[1] * math.cos(rad)
            la, lb = crossing_lift(a), crossing_lift(b)
            pitch = math.degrees(math.atan2(gz(*b) + lb - gz(*a) - la, math.hypot(tx, ty)))
            lift = (la + lb) / 2.0
            transforms.append(unreal.Transform(unreal.Vector(mid[0] - ox, mid[1] - oy, gz(mid[0], mid[1]) - 35.0 + lift),
                                               unreal.Rotator(0.0, pitch if along_x else 0.0, yaw),
                                               unreal.Vector(1.0, 1.0, 1.0)))
    instance_actor(PREFIX + "Rails", FOLDER + "Rail", mesh, transforms)
    log("rails: removed %d, %d panels" % (removed, len(transforms)))
    step_rail_pieces()


# ---- r7: level crossings (convoy map style) and the depot switch ladder ----------------------------------------
RAIL_HEAD = 24.0                       # a panel's rail head above the ground
RAIL_MESH_DIR = MAP_PATH.rsplit("/", 1)[0] + "/SK_Spreeinsel/Rails"
RAIL_FBX = SAVED + "r7/rail/"
ANDREAS = "/Game/RTS_Survival/Meshes/Civilian/Rails/Field_BerlinKanal/SM_BKU_Andreaskreuz"


def crossing_lift(p):
    """panels within 9 m of a level crossing: rail head 5 cm over the lane ribbon (lane GroundOffset). r7 check: the
    tram track lies at +14, so the head (+24) and deck stood 9-10 cm proud of it: lowered up to 6 cm as well."""
    for c in L().get("crossings", []):
        d = math.hypot(p[0] - c["x"], p[1] - c["y"])
        if d < 1600.0:                      # full within 6 m, fading out by 16 m (panels tilt: no step at a joint)
            full = max(-6.0, float(c["offset"]) + 5.0 - RAIL_HEAD)
            return full * min(1.0, max(0.0, (1600.0 - d) / 1000.0))
    return 0.0


def _import_fbx(fbx, name):
    t = unreal.AssetImportTask()
    t.filename = fbx
    t.destination_path = RAIL_MESH_DIR
    t.destination_name = name
    t.replace_existing = True
    t.automated = True
    t.save = False
    opt = unreal.FbxImportUI()
    opt.import_mesh = True
    opt.import_materials = False
    opt.import_textures = False
    opt.import_as_skeletal = False
    opt.static_mesh_import_data.combine_meshes = True
    opt.static_mesh_import_data.auto_generate_collision = False
    opt.static_mesh_import_data.generate_lightmap_u_vs = True
    opt.static_mesh_import_data.remove_degenerates = True
    t.options = opt
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    return unreal.load_asset(RAIL_MESH_DIR + "/" + name)


def step_rail_meshes():
    """import spi_rail_meshes.py's FBX files (depot throats, crossing decks) with the track's materials"""
    track = unreal.load_asset(RAIL_MESH)
    mats = [m.material_interface for m in track.get_editor_property("static_materials")]
    names = ["SM_SPI_DepotThroat_s", "SM_SPI_DepotThroat_n"] + ["SM_SPI_Crossing_" + c["id"] for c in L()["crossings"]]
    out = {}
    for n in names:
        m = _import_fbx(RAIL_FBX + n + ".fbx", n)
        if m is None:
            raise RuntimeError("import failed " + n)
        sm = m.get_editor_property("static_materials")
        for i in range(len(sm)):
            m.set_material(i, mats[min(i, len(mats) - 1)])
        unreal.EditorAssetLibrary.save_loaded_asset(m, False)
        b = m.get_bounding_box()
        out[n] = [round(v) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)]
    log("rail meshes %s" % out)
    return out


def _rail_piece(label, mesh_path, x, y, z, yaw=0.0):
    a = actors_sub().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.STATIC)
    c.set_static_mesh(unreal.load_asset(mesh_path))
    c.set_collision_profile_name("NoCollision")
    c.set_editor_property("can_ever_affect_navigation", False)
    a.set_actor_label(PREFIX + "RailPiece_" + label)
    a.set_folder_path(FOLDER + "Rail")
    return a


def step_rail_pieces():
    removed = W.clear_prefix(PREFIX + "RailPiece_")
    n = 0
    for half, th in L().get("depot_throat", {}).items():
        mp = RAIL_MESH_DIR + "/SM_SPI_DepotThroat_" + half
        if unreal.EditorAssetLibrary.does_asset_exist(mp):
            _rail_piece("DepotThroat_" + half, mp, th["T1"][0], th["T1"][1], 0.0)
            n += 1
    for c in L().get("crossings", []):
        mp = RAIL_MESH_DIR + "/SM_SPI_Crossing_" + c["id"]
        if unreal.EditorAssetLibrary.does_asset_exist(mp):
            _rail_piece("Crossing_" + c["id"], mp, c["x"], c["y"], gz(c["x"], c["y"]) - 35.0 + crossing_lift((c["x"], c["y"])))
            n += 1
    log("rail pieces: removed %d, placed %d" % (removed, n))


# ======================================================================================================== dressing
def dress():
    return json.load(open(DRESS_FILE))


DARK_RUBBLE_PIECES = ("B7_WallCore",)


def dark_rubble_mi():
    """The kit rubble with its pale dust (0.235) brought down to this map's ground tone; the CPD tint never reaches it."""
    return local_mi("MI_SPI_RuinRubbleDark", RUIN_KIT + "Materials/MI_BerlinRuin_Rubble",
                    vectors={"RuinRubbleColor": (0.68, 0.64, 0.6, 1.0), "RuinDustColor": (0.135, 0.122, 0.105, 1.0)},
                    scalars={"RuinDustOpacity": 0.6, "RuinDustStrength": 1.0})


def step_ruins():
    """Play-area ruins: one destructible BP_BerlinRuin_<piece> each (tint + soot in custom primitive data); backdrop
    ruins in the camera margin: instanced plain meshes, no collision."""
    W.require_map()
    ruins = dress()["ruins"]
    removed = W.clear_prefix(PREFIX + "Ruin_")
    counts, backdrop = {}, {}
    dark_rubble = dark_rubble_mi()
    for index, e in enumerate(ruins):
        piece = e["piece"]
        if e["kind"] == "backdrop":
            backdrop.setdefault(piece, []).append(e)
            continue
        actor = spawn_asset(RUIN_KIT + "Blueprints/BP_BerlinRuin_" + piece, unreal.Vector(e["x"], e["y"], e["z"]),
                            unreal.Rotator(0.0, 0.0, e["yaw"]))
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        if comp is not None:
            t = e["tint"]
            comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(t[0], t[1], t[2], e["soot"]))
            if piece in DARK_RUBBLE_PIECES:     # r5: B7's 13 x 16 m rubble base takes no decals and read as a pale slab
                comp.set_material(1, dark_rubble)
        actor.set_actor_label("%sRuin_%s_%04d" % (PREFIX, piece, index))
        actor.set_folder_path(FOLDER + "Ruins/" + e["kind"])
        counts[piece] = counts.get(piece, 0) + 1
    for piece, items in backdrop.items():
        mesh = unreal.load_asset(RUIN_KIT + "Meshes/SM_BerlinRuin_" + piece)
        transforms = [unreal.Transform(unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]),
                                       unreal.Vector(1.0, 1.0, 1.0)) for e in items]
        instance_actor("%sRuin_Backdrop_%s" % (PREFIX, piece), FOLDER + "Ruins/Backdrop", mesh, transforms,
                       cpd=(0.9, 0.9, 0.88, 1.1))
    log("ruins: removed %d, actors %d %s, backdrop instances %d" % (
        removed, sum(counts.values()), counts, sum(len(v) for v in backdrop.values())))


def step_feet():
    W.require_map()
    feet = dress()["feet"]
    removed = W.clear_prefix(PREFIX + "Foot_")
    material = unreal.load_asset(RUIN_KIT + "Materials/MI_BerlinRuin_Rubble_Foot")
    groups = {}
    for mesh, x, y, z, yaw, scale, bucket in feet:
        groups.setdefault((mesh, bucket), []).append(
            unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw), unreal.Vector(scale, scale, scale)))
    missing = set()
    for (name, bucket), items in sorted(groups.items()):
        mesh = unreal.load_asset(RUIN_KIT + "Footprints/" + name)
        if mesh is None:
            missing.add(name)
            continue
        instance_actor("%sFoot_%s_%d" % (PREFIX, name.replace("SM_BerlinFoot_", ""), bucket),
                       FOLDER + "Ruins/Footprints", mesh, items, material=material, cpd=FOOT_TINTS[bucket])
    log("feet: removed %d, placed %d in %d components, missing %s" % (removed, len(feet), len(groups), sorted(missing)))


def step_actors():
    """Heaps, trees, wrecks, crates, the church BPs, mine headframe and spoil from the dress file."""
    W.require_map()
    entries = dress()["actors"]
    removed = W.clear_prefix(PREFIX + "Dress_")
    missing, placed = set(), 0
    for e in entries:
        bp = e["bp"]
        if not unreal.EditorAssetLibrary.does_asset_exist(bp):
            missing.add(bp)
            continue
        if "pts" in e:                          # r7: a crushable spline fence through the points (dfs_r6.place_spline)
            actor = spawn_asset(bp, unreal.Vector(e["x"], e["y"], gz(e["x"], e["y"])))
            spline = actor.get_component_by_class(unreal.SplineComponent)
            spline.clear_spline_points(False)
            for x, y in e["pts"]:
                spline.add_spline_point(unreal.Vector(x - e["x"], y - e["y"], gz(x, y) - gz(e["x"], e["y"])),
                                        unreal.SplineCoordinateSpace.LOCAL, False)
            for i in range(len(e["pts"])):
                spline.set_spline_point_type(i, unreal.SplinePointType.LINEAR, False)
            spline.set_closed_loop(False, False)
            spline.update_spline()
            spline.set_editor_property("spline_has_been_edited", True)
            try:
                actor.set_editor_property("piece_health", actor.get_editor_property("piece_health"))  # reruns construction
            except Exception:
                actor.rerun_construction_scripts()
            actor.set_actor_label(PREFIX + "Dress_" + e["label"])
            actor.set_folder_path(FOLDER + e["folder"])
            placed += 1
            continue
        actor = spawn_asset(bp, unreal.Vector(e["x"], e["y"], e["z"]), unreal.Rotator(0.0, 0.0, e["yaw"]))
        s = e["scale"]
        if s != [1.0, 1.0, 1.0]:
            actor.set_actor_scale3d(unreal.Vector(s[0], s[1], s[2]))
        comps = actor.get_components_by_class(unreal.StaticMeshComponent)
        if "tint" in e and comps:
            set_cpd(comps[0], RUBBLE_TINTS[e["tint"]])
        if "cpd" in e:
            for comp in comps:
                comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*e["cpd"]))
        if e.get("collision") is False:
            actor.set_actor_enable_collision(False)
            for comp in comps:
                comp.set_editor_property("can_ever_affect_navigation", False)
        actor.set_actor_label(PREFIX + "Dress_" + e["label"])
        actor.set_folder_path(FOLDER + e["folder"])
        placed += 1
    log("actors: removed %d, placed %d, missing %s" % (removed, placed, sorted(missing)))


_MESH = {}


def _mesh(path):
    if path not in _MESH:
        _MESH[path] = unreal.load_asset(path)
    return _MESH[path]


def _fit_scale(e, mesh):
    sc = list(e["scale"])
    fit = e.get("fit")
    if not fit:
        return sc
    b = mesh.get_bounding_box()
    dia = max(b.max.x - b.min.x, b.max.y - b.min.y)
    hgt = b.max.z - b.min.z
    if "xy_max" in fit:
        k = fit["xy_max"] / dia
        return [k, k, k]
    if "xy" in fit:
        sc[0] = sc[1] = fit["xy"] / dia
    if "z" in fit:
        sc[2] = fit["z"] / hgt
    return sc


def _base_z(e, mesh, sc):
    """Mesh seated on the lowest ground under its rotated bounding box, 2 cm sunk (bku_r5._base_z)."""
    b = mesh.get_bounding_box()
    rot = unreal.Rotator(e.get("roll", 0.0), e.get("pitch", 0.0), e["yaw"])
    tf = unreal.Transform(unreal.Vector(0.0, 0.0, 0.0), rot, unreal.Vector(*sc))
    corners = [tf.transform_location(unreal.Vector(cx, cy, cz)) for cx in (b.min.x, b.max.x)
               for cy in (b.min.y, b.max.y) for cz in (b.min.z, b.max.z)]
    low = min(c.z for c in corners)
    g = min(gz(e["x"] + c.x, e["y"] + c.y) for c in corners)
    base = e["z"] - gz(e["x"], e["y"])          # the generator's explicit z offset (pit floor, dz)
    return g + base - low - 2.0


# r5: map-local material children the dress file's meshes name (created before the meshes are placed)
WORN_STEEL = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/M_BF_Crane_WornSteel"
# brewery tanks: the parent's MetalAdd 0.88 mirrored the sky white -> dark rust-grey flat colour, low metal
LOCAL_MESH_MIS = {"MI_SPI_TankSteel": (WORN_STEEL, {"FlatColor": (0.085, 0.068, 0.052, 1.0)},
                                       {"Gain": 0.8, "Blend": 0.85, "MetalScale": 0.15, "MetalAdd": 0.1})}


def step_meshes():
    """Static props from the dress file: church piers, Friedhof walls + gate posts, the mine's tube and carts."""
    W.require_map()
    for name, (parent, vectors, scalars) in LOCAL_MESH_MIS.items():
        local_mi(name, parent, vectors=vectors, scalars=scalars)
    entries = dress()["meshes"]
    removed = W.clear_prefix(PREFIX + "Mesh_")
    placed, missing = 0, set()
    for e in entries:
        mesh = _mesh(e["mesh"])
        if mesh is None:
            missing.add(e["mesh"])
            continue
        sc = _fit_scale(e, mesh)
        z = _base_z(e, mesh, sc) if e.get("seat") == "base" else e["z"]
        a = actors_sub().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(e["x"], e["y"], z),
                                                unreal.Rotator(e.get("roll", 0.0), e.get("pitch", 0.0), e["yaw"]))
        c = a.static_mesh_component
        c.set_static_mesh(mesh)
        c.set_mobility(unreal.ComponentMobility.STATIC)
        a.set_actor_scale3d(unreal.Vector(*sc))
        if not e.get("collision", True):
            c.set_collision_profile_name("NoCollision")
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_editor_property("can_ever_affect_navigation", bool(e.get("nav", True) and e.get("collision", True)))
        if e.get("mat"):
            m = unreal.load_asset(e["mat"])
            for slot in range(c.get_num_materials()):
                c.set_material(slot, m)
        if e.get("cpd"):
            c.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*e["cpd"]))
        a.set_actor_label(PREFIX + "Mesh_" + e["label"])
        a.set_folder_path(FOLDER + e["folder"])
        placed += 1
    log("meshes: removed %d, placed %d, missing %s" % (removed, placed, sorted(missing)))


def step_stones():
    W.require_map()
    stones = dress()["stones"]
    removed = W.clear_prefix(PREFIX + "Graves_")
    groups = {}
    for s in stones:
        groups.setdefault(s["mesh"], []).append(unreal.Transform(
            unreal.Vector(s["x"], s["y"], s["z"] - 3.0), unreal.Rotator(s["roll"], s["pitch"], s["yaw"]),
            unreal.Vector(1.0, 1.0, 1.0)))
    mat = unreal.load_asset(CH + "MI_Church_GraveStone")
    for path, items in groups.items():
        instance_actor(PREFIX + "Graves_" + path.rsplit("_", 1)[1], FOLDER + "Church/Graves", _mesh(path), items,
                       collision=False, material=mat, cpd=STONE_CPD)
    log("stones: removed %d, %d in %d groups" % (removed, len(stones), len(groups)))


# r5: the Crater_Decals pack (parent M_Decal_Standard) lerps roughness and metallic from its textures and shows a sky
# sheen from the RTS camera; map-local children make them matte dirt (lb_map_build r5/r6), the shared pack untouched
PACK_DECALS = "/Game/Crater_Decals/"
DECAL_MATTE = {"RoughnessLerpA": 0.9, "RoughnessLerpB": 1.0, "MetallicLerpA": 0.0, "MetallicLerpB": 0.0, "Specular": 0.1,
               "BaseColour_Brightness": 0.6, "OpacityLerpB": 0.8}


def decal_material(path):
    if not path.startswith(PACK_DECALS):
        return unreal.load_asset(path)
    if unreal.load_asset(path) is None:
        return None
    return local_mi("MI_SPI_" + path.rsplit("/", 1)[1].replace("MI_Decal_", "Decal_"), path, scalars=DECAL_MATTE)


def step_decals():
    """Ground decals from the dress file. r5: "size2" (the second axis, along yaw) and "depth" are optional, so long
    strips can lie along a wall or a pad edge: decal_size = (depth, size / 2 across yaw + 90, size2 / 2 along yaw)."""
    W.require_map()
    decals = dress()["decals"]
    removed = W.clear_prefix(PREFIX + "Decal_")
    mats, missing = {}, set()
    placed = 0
    for i, e in enumerate(decals):
        if e["mat"] not in mats:
            mats[e["mat"]] = decal_material(e["mat"])
        m = mats[e["mat"]]
        if m is None:
            missing.add(e["mat"])
            continue
        a = actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"] + 20.0),
                                                unreal.Rotator(0.0, -90.0, e["yaw"]))
        c = a.decal
        c.set_decal_material(m)
        half = e["size"] / 2.0
        c.set_editor_property("decal_size", unreal.Vector(float(e.get("depth", 160.0)), half, e.get("size2", e["size"]) / 2.0))
        c.set_editor_property("sort_order", e.get("sort", 1))
        c.set_fade_screen_size(0.003)
        if "color" in e:
            c.set_editor_property("decal_color", unreal.LinearColor(*e["color"]))
        a.set_actor_label("%sDecal_%s_%04d" % (PREFIX, e["kind"], i))
        a.set_folder_path(FOLDER + "Decals/" + e["kind"])
        placed += 1
    log("decals: removed %d, placed %d, missing %s" % (removed, placed, sorted(missing)))


def step_chunks():
    """r5: small rubble pieces (DBK chunks, planks, casks) from the dress file's "chunks", one instanced actor per mesh,
    no collision, no navigation effect: the pad-edge rims and the brewery yard litter."""
    W.require_map()
    chunks = dress().get("chunks", [])
    removed = W.clear_prefix(PREFIX + "Chunks_")
    groups, missing = {}, set()
    for s in chunks:
        sc = s.get("scale", 1.0)
        groups.setdefault(s["mesh"], []).append(unreal.Transform(
            unreal.Vector(s["x"], s["y"], s["z"]), unreal.Rotator(s.get("roll", 0.0), s.get("pitch", 0.0), s["yaw"]),
            unreal.Vector(sc, sc, sc)))
    for path, items in groups.items():
        mesh = _mesh(path)
        if mesh is None:
            missing.add(path)
            continue
        instance_actor(PREFIX + "Chunks_" + path.rsplit("/", 1)[1], FOLDER + "Chunks", mesh, items, collision=False)
    log("chunks: removed %d, %d in %d groups, missing %s" % (removed, len(chunks), len(groups), sorted(missing)))


LANE_BP = {"sett": "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane/BP_GroundPathSpline_BerlinSett",
           "track": "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane/BP_GroundPathSpline_BerlinTrack"}


def step_lanes():
    """Street surfaces (r1, critique 1): Berlin sett / track lane splines (bku_r5.place_lanes) on every street."""
    W.require_map()
    removed = W.clear_prefix(PREFIX + "Lane_")
    out = []
    for ln in L()["lanes"]:
        p0 = ln["points"][0]
        a = spawn_asset(LANE_BP[ln["kind"]], unreal.Vector(p0[0], p0[1], gz(*p0) + 100.0))
        a.set_actor_label(PREFIX + "Lane_" + ln["name"])
        a.set_folder_path(FOLDER + "Lanes")
        a.tags = [unreal.Name("PCG_NoStonesPath")]
        spline = a.get_component_by_class(unreal.SplineComponent)
        spline.set_spline_points([unreal.Vector(x, y, gz(x, y) + 120.0) for x, y in ln["points"]],
                                 unreal.SplineCoordinateSpace.WORLD, True)
        spline.set_editor_property("spline_has_been_edited", True)
        a.set_editor_property("GroundOffset", float(ln.get("offset", 20.0)))   # r5: side roads tuck under
        a.set_editor_property("PathWidth", ln["width"] + 1.0)
        a.set_editor_property("PathWidth", ln["width"])
        out.append(ln["name"])
    log("lanes: removed %d, placed %d" % (removed, len(out)))


def step_dress():
    for step in (step_lanes, step_canal, step_rails, step_ruins, step_feet, step_actors, step_meshes, step_stones, step_chunks,
                 step_decals):
        step()
    log("dress done")


# ======================================================================================================== rebuild
def step_bakes():
    world = W.world()
    for cmd in ("RTS.GroundSurface.BakeSurfaceMap", "RTS.AmbientFx.BakeSandMask"):
        unreal.SystemLibrary.execute_console_command(world, cmd)
        log("bake: %s" % cmd)


def export_asbuilt():
    out = []
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        lab = a.get_actor_label()
        cls = a.get_class().get_name()
        keep = lab.startswith((PREFIX + "Res_", PREFIX + "Cap_", PREFIX + "SkirmishAI", PREFIX + "Dress_Church",
                               PREFIX + "Dress_Mine"))
        if not (keep or "playerstart" in cls.lower()):
            continue
        o, ext = a.get_actor_bounds(False)
        loc, rot = a.get_actor_location(), a.get_actor_rotation()
        out.append(dict(label=lab, cls=cls, x=loc.x, y=loc.y, z=loc.z, yaw=rot.yaw, bx=o.x, by=o.y, ex=ext.x,
                        ey=ext.y, ez=ext.z))
    json.dump(out, open(SAVED + "asbuilt.json", "w"), indent=0)
    log("asbuilt: %d actors" % len(out))


def step_rebuild_r7():
    """r7 (nullrhi throwaway editor): new landscape + all dressing; lighting and gameplay actors are unchanged by r7.
    Follow with W.rebuild_nav_and_save()."""
    W.require_map()
    W.LAYOUT = {}
    W.HEIGHTS = None
    L()
    W.step_landscape()
    no_baked_collision()
    step_rail_meshes()
    step_dress()
    step_bakes()                          # CPU only (landscape traces + weightmaps): fine under -nullrhi
    export_asbuilt()
    log("rebuild r7 done")


def step_rebuild(landscape=True):
    """One polish-round pass after regenerating terrain + dressing. Follow with _defer = S.W.rebuild_nav_and_save()."""
    W.require_map()
    W.LAYOUT = {}
    W.HEIGHTS = None
    L()
    if landscape:
        W.step_landscape()
        no_baked_collision()
    step_lighting()
    step_gameplay()
    step_dress()
    step_bakes()
    export_asbuilt()
    log("rebuild done")


def readback():
    out = {}
    for actor in W.all_actors():
        label = actor.get_actor_label()
        if label.startswith(PREFIX + "SkirmishAI"):
            out[label] = {"player": actor.get_editor_property("controlled_player"),
                          "personality": str(actor.get_editor_property("personality")),
                          "loc": str(actor.get_actor_location())}
    counts = {}
    for actor in W.all_actors():
        lab = actor.get_actor_label()
        if lab.startswith(PREFIX):
            k = lab[len(PREFIX):].split("_")[0]
            counts[k] = counts.get(k, 0) + 1
    out["counts"] = counts
    log("readback %s" % json.dumps(out, indent=0))
    return out
