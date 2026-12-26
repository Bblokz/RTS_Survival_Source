"""Puts gen/Ger_Warschau_dress.json (warsaw_dress_gen.py) into the open map. Labels:
CITY_ ruins and props, STAND_<package>_ ruins that stand in for a package, FOOT_ rubble skirts, HEAP_ rubble in closed lots, BELT_ the city outside the line of play,
VEG_ dry growth, DECAL_ marks, RES_ resource fields, RAILS_ goods yard, HAZE_ low dust. Everything repeated is instanced."""
import json
import os

import unreal

import warsaw_common as pc
import warsaw_placement_import as imp

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
BERLIN, HAUS = ENV + "Berlin/RuinKit/", ENV + "Paris/Haussmann/"
KUV = ENV + "Kursk/Vegetation/Meshes/SM_KUV_"
FOOT_TINT = ((0.44, 0.39, 0.33, 1.0, 0.45), (0.40, 0.36, 0.31, 1.15, 0.6), (0.47, 0.41, 0.34, 0.8, 0.35), (0.38, 0.35, 0.31, 1.1, 0.6))
HEAP_TINT = {4: (0.74, 0.70, 0.66, 1.0, 0.55), 5: (0.80, 0.75, 0.70, 0.9, 0.5), 6: (0.56, 0.53, 0.50, 1.1, 0.6), 7: (0.66, 0.64, 0.62, 1.1, 0.6), 8: (0.56, 0.55, 0.54, 1.2, 0.7)}


def _load():
    """The dress plan without the things of repairs_r6.json, which were taken out of the saved map by hand (run_repair.sh)."""
    with open(pc.GEN + "Ger_Warschau_dress.json") as handle:
        data = json.load(handle)
    with open(pc.ROOT + "Source/Tools/WarsawMap/terrain/repairs_r6.json") as handle:
        out = json.load(handle)
    near = lambda x, y, spots, r: any((x - q[-2]) ** 2 + (y - q[-1]) ** 2 < r * r for q in spots)
    data["grass"] = [e for e in data["grass"] if not near(e[1], e[2], out["pits"], out["pit_radius"])]
    data["line"] = [e for e in data["line"] if not any(n == "SM_WAR_Line_" + e[0] and near(e[1], e[2], [(x, y)], 340.0) for n, x, y in out["fronts"])]
    data["actors"] = [e for e in data["actors"] if not any(e["bp"].endswith("/" + n) and near(e["x"], e["y"], [(x, y)], 50.0) for n, x, y in out["cover"])]
    return data


def _class(cache, path):
    if path not in cache:
        cache[path] = unreal.EditorAssetLibrary.load_blueprint_class(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
        if cache[path] is None:
            pc.MISSING.add(path)
    return cache[path]

ENV_TENEMENTS = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/"


def _open(package):
    """True while this package has not been delivered (or the thing belongs to nobody)."""
    return not package or not imp.delivered(package)


def _only_seen(comp, shadow=False, cull=0):
    comp.set_editor_property("can_ever_affect_navigation", False)
    comp.set_editor_property("cast_shadow", shadow)
    if not shadow:                                       # small and flat things: not in the distance field scene (cost, and NIL matrix errors come from there)
        comp.set_editor_property("affect_distance_field_lighting", False)
    if cull:
        comp.set_editor_property("instance_end_cull_distance", cull)
        comp.set_editor_property("instance_start_cull_distance", int(cull * 0.8))


def _group(label, folder, mesh_path, at, material=None, cpd=None, shadow=False, cull=0):
    mesh = unreal.load_asset(mesh_path)
    if mesh is None:
        pc.MISSING.add(mesh_path)
        return 0
    actor = pc.instance_actor(label, folder, mesh, at, collision=False, material=material, cpd=cpd)
    _only_seen(actor.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent), shadow, cull)
    return len(at)


def step_city():
    pc.require_map()
    data, cache = _load(), {}
    pc.clear_prefix("CITY_")
    pc.clear_prefix("RES_")
    for actor in pc.all_actors():
        if actor.get_actor_label().startswith("STAND_") and "_ruin_" in actor.get_actor_label():
            pc.actors_sub().destroy_actor(actor)
    ruins = 0
    for i, e in enumerate(data["ruins"]):
        if not _open(e["package"]):
            continue
        name = HAUS + "Blueprints/BP_ParisHaus_" + e["piece"][2:] if e["piece"].startswith("H_") else BERLIN + "Blueprints/BP_BerlinRuin_" + e["piece"]
        cls = _class(cache, name)
        if cls is None:
            continue
        label = "STAND_%s_ruin_%04d" % (e["package"], i) if e["package"] else "CITY_%s_%04d" % (e["piece"], i)
        actor = pc.spawn(cls, e["x"], e["y"], e["z"], e["yaw"], label, pc.FOLDER + ("StandIns" if e["package"] else "City/" + e["kind"]))
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        if comp is not None:
            comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*e["tint"], e["soot"]))
        ruins += 1
    for i, e in enumerate(data["actors"]):
        cls = _class(cache, e["bp"])
        if cls is not None:
            label = "RES_" + e["label"] if e["kind"] == "Resources" else "CITY_%s_%04d" % (e["kind"], i)
            thing = pc.spawn(cls, e["x"], e["y"], e["z"], e["yaw"], label, pc.FOLDER + "City/" + e["kind"], e["scale"] if e["scale"] != 1.0 else None)
            if e["bp"].endswith("Radixite_Crater0") and unreal.EditorAssetLibrary.does_asset_exist(pc.ASSETS + "/M_WAR_CraterEarth"):          # its own material has a pale yellow rim
                for comp in thing.get_components_by_class(unreal.StaticMeshComponent):
                    if comp.static_mesh and comp.static_mesh.get_name().startswith("SM_Crater"):
                        comp.set_material(0, unreal.load_asset(pc.ASSETS + "/M_WAR_CraterEarth"))
    pc.clear_prefix("STAND_river_hull")
    if _open("river"):
        barge = unreal.load_asset("/Game/RTS_Survival/Meshes/Berlin/Harbour/SM_Berlin_Barge") or unreal.load_asset(data["barge"])
        for i, (key, x, y, z, yaw, a, b) in enumerate(data["hulls"]):
            turn = yaw if a >= b else yaw + 90.0
            actor = pc.spawn(unreal.StaticMeshActor, x, y, z - 60.0, turn, "STAND_river_hull_%02d" % i, pc.FOLDER + "StandIns", [max(a, b) / 2800.0, min(a, b) / 534.0, 0.9])
            actor.static_mesh_component.set_static_mesh(barge)
    pc.log("city: ruins %d of %d, things %d" % (ruins, len(data["ruins"]), len(data["actors"])))


def step_rubble():
    pc.require_map()
    data = _load()
    dust = unreal.load_asset(BERLIN + "Materials/MI_BerlinRuin_Rubble_Foot")
    for prefix in ("FOOT_", "HEAP_", "BELT_"):
        pc.clear_prefix(prefix)
    groups, n = {}, 0
    for name, x, y, z, yaw, s, tint, package in data["feet"]:
        if _open(package):
            groups.setdefault((name, tint), []).append(pc.transform(x, y, z, yaw, scale=s))
    for (name, tint), at in sorted(groups.items()):
        n += _group("FOOT_%s_%d" % (name[14:], tint), pc.FOLDER + "City/Footprints", BERLIN + "Footprints/" + name, at, dust, FOOT_TINT[tint])
    heaps = {}
    for name, x, y, z, yaw, s, kind, package in data["belt"]:
        if _open(package):
            heaps.setdefault((name, kind, package), []).append(pc.transform(x, y, z, yaw, scale=s))
    for (name, kind, package), at in sorted(heaps.items()):
        short = name.rsplit("/", 1)[1][3:]
        label = "STAND_%s_heaps_%s_%d" % (package, short, kind) if package else "%s%s_%d" % ("HEAP_" if kind < 6 else "BELT_", short, kind)
        pc.clear_prefix(label)
        n += _group(label, pc.FOLDER + ("StandIns" if package else "City/Heaps" if kind < 6 else "Belt"), name, at, dust if "DebrisBed" in name else None, HEAP_TINT[kind], shadow=kind != 8)
    pc.log("rubble instances %d" % n)


def step_green():
    pc.require_map()
    pc.clear_prefix("VEG_")
    pc.make_instance("MI_WAR_Growth", ENV + "Kursk/Vegetation/Materials/MI_KU_Vegetation", {}, {"TintA": (0.62, 0.56, 0.46, 1.0), "TintB": (0.80, 0.71, 0.57, 1.0)})      # dusty: Kursk's greens glow on this ground
    dull = unreal.load_asset(pc.ASSETS + "/MI_WAR_Growth")
    groups, n = {}, 0
    for name, x, y, z, yaw, s in _load()["grass"]:                       # four parts of the map, so that far parts drop out
        groups.setdefault((name, int(x > 0) * 2 + int(y > 0)), []).append(pc.transform(x, y, z, yaw, scale=s))
    for (name, part), at in sorted(groups.items()):
        n += _group("VEG_%s_%d" % (name, part), pc.FOLDER + "Growth", KUV + name, at, dull, shadow=name.startswith(("Blackthorn", "Reed")), cull=15000)
    pc.log("growth %d" % n)


def step_rails():
    """The goods yard's tracks belong to BP_WAR_RailTracks of the package Vault since round 3; an empty list only clears mine."""
    pc.require_map()
    pc.clear_prefix("RAILS_")
    if not _load()["rails"]:
        return
    mesh = "/Game/RTS_Survival/Meshes/Civilian/Rails/SM_railway_road"
    box = unreal.load_asset(mesh).get_bounding_box()
    length, at = box.max.x - box.min.x, []
    import math
    for x, y, z, yaw in _load()["rails"]:
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        for k in range(3):
            q = (x + c * length * k, y + s * length * k)
            at.append(pc.transform(q[0], q[1], pc.ground_z(*q) - 17.0, yaw))
    pc.log("rails %d" % _group("RAILS_Goods", pc.FOLDER + "City/Rails", mesh, at))


def step_kerbs():
    pc.require_map()
    pc.clear_prefix("KERB_")
    pc.make_instance("MI_WAR_Kerb", "/Engine/BasicShapes/BasicShapeMaterial", {}, {"Color": (0.075, 0.070, 0.063, 1.0)})
    parts = {}
    for x, y, z, yaw in _load()["kerbs"]:
        parts.setdefault(int(x > 0) * 2 + int(y > 0), []).append(unreal.Transform(unreal.Vector(x, y, z - 5.0), pc.rot(yaw), unreal.Vector(1.98, 0.20, 0.24)))
    for part, at in parts.items():
        _group("KERB_%d" % part, pc.FOLDER + "City/Kerbs", "/Engine/BasicShapes/Cube", at, unreal.load_asset(pc.ASSETS + "/MI_WAR_Kerb"), cull=16000)
    pc.log("kerb stones %d" % sum(len(a) for a in parts.values()))


def step_line():
    """Low street walls of the package Tenements between its houses (warsaw_line_walls.py). With collision: soldiers and tanks go round them, the navmesh too."""
    pc.require_map()
    pc.clear_prefix("LINE_")
    folder, parts = ENV_TENEMENTS, {}
    for name, x, y, z, yaw, scale, colour in _load().get("line", []):
        parts.setdefault((name, colour), []).append(pc.transform(x, y, z, yaw, scale=scale))
    for (name, colour), at in parts.items():
        mesh, plaster = unreal.load_asset(folder + "Line/SM_WAR_Line_" + name), unreal.load_asset(folder + "Materials/MI_WAR_Wall_" + colour)
        if mesh is None or plaster is None:
            pc.MISSING.add("line %s %s" % (name, colour))
            continue
        comp = pc.instance_actor("LINE_%s_%s" % (name, colour), pc.FOLDER + "City/Line", mesh, at).get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
        comp.set_material(0, plaster)
    pc.log("street walls %d" % sum(len(a) for a in parts.values()))


def step_roads():
    """Road meshes of warsaw_roads_gen.py, imported by run_roads.sh. Only seen."""
    pc.require_map()
    pc.clear_prefix("ROAD_")
    path, n = pc.GEN + "roads/roads.json", 0
    if not os.path.exists(path):
        return
    with open(path) as handle:
        chunks = json.load(handle)
    for e in chunks:
        mesh = unreal.load_asset(pc.ASSETS + "/Roads/Meshes/" + e["name"])
        if mesh is None:
            pc.MISSING.add(e["name"])
            continue
        actor = pc.actors_sub().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*e["at"]))
        comp = actor.static_mesh_component
        comp.set_static_mesh(mesh)
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
        comp.set_editor_property("cast_shadow", False)
        comp.set_editor_property("affect_distance_field_lighting", False)
        comp.set_editor_property("receives_decals", True)
        actor.set_actor_label("ROAD_" + e["name"][12:])
        actor.set_folder_path(pc.FOLDER + "City/Roads/" + e["road"])
        n += 1
    start, mesh = pc.GEN + "start/start.json", unreal.load_asset(pc.ASSETS + "/Meshes/SM_WAR_StartRails")
    if os.path.exists(start) and mesh is not None:                              # the torn tram line on the start square. Only seen
        with open(start) as handle:
            actor = pc.actors_sub().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*json.load(handle)["at"]))
        comp = actor.static_mesh_component
        comp.set_static_mesh(mesh)
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
        comp.set_editor_property("affect_distance_field_lighting", False)
        actor.set_actor_label("ROAD_StartRails")
        actor.set_folder_path(pc.FOLDER + "City/Roads/start")
    else:
        pc.MISSING.add("SM_WAR_StartRails")
    pc.log("road meshes %d of %d" % (n, len(chunks)))


def step_decals():
    pc.require_map()
    pc.clear_prefix("DECAL_")
    cache = {}
    for i, e in enumerate(_load()["decals"]):
        if e["mat"] not in cache:
            cache[e["mat"]] = unreal.load_asset(e["mat"])
        if cache[e["mat"]] is None:
            pc.MISSING.add(e["mat"])
            continue
        actor = pc.actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"] + 20.0), pc.rot(e["yaw"], -90.0))
        actor.decal.set_decal_material(cache[e["mat"]])
        actor.decal.set_editor_property("decal_size", unreal.Vector(160.0, *((e["size"] / 2.0, e["wide"] / 2.0) if e.get("along") else (e.get("wide", e["size"]) / 2.0, e["size"] / 2.0))))
        actor.decal.set_editor_property("sort_order", {"manhole": 2, "crater": 0, "spill": 1, "tram": 1}.get(e["kind"], 0))
        actor.decal.set_fade_screen_size(0.006)
        actor.set_actor_label("DECAL_%s_%04d" % (e["kind"], i))
        actor.set_folder_path(pc.FOLDER + "Marks/" + e["kind"])
    pc.log("decals placed")


def run_all():
    step_city()
    step_rubble()
    step_green()
    step_rails()
    step_kerbs()
    step_line()
    step_roads()
    step_decals()
