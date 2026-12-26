"""Puts Coop_Paris_dress.json (paris_dress_gen.py) into the open map. Labels: CITY_ ruins and props, FOOT_ rubble skirts,
MARK_ decals, BELT_ the ruined belt outside the play area, RES_ resource fields, HAZE_ low haze at the catacombs."""
import json
import math
import os
import random

import unreal

import paris_common as pc

RUIN_KIT = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/"
HAUS = "/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/"
TINTS = ((1.02, 1.0, 0.96, 1.0, 0.45), (0.92, 0.92, 0.92, 1.15, 0.6), (1.08, 1.05, 0.98, 0.8, 0.35), (0.84, 0.85, 0.87, 1.1, 0.6))


def _load():
    with open(pc.GEN + "Coop_Paris_dress.json", "r") as handle:
        return json.load(handle)


def _grey(tint):
    """Round 6: tan stone in blue shade looked green.  Less yellow, a little red, far less colour of its own."""
    shade = sum(tint[:3]) / 3.0
    return (shade * 1.045, shade * 0.965, shade * 0.975, tint[3], 0.72)


def _class(cache, path, missing):
    if path not in cache:
        cache[path] = unreal.EditorAssetLibrary.load_blueprint_class(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
        if cache[path] is None:
            missing.add(path)
    return cache[path]


def step_city():
    pc.require_map()
    data, cache, missing = _load(), {}, set()
    removed = pc.clear_prefix("CITY_") + pc.clear_prefix("RES_")
    for i, e in enumerate(data["ruins"]):
        if e["kind"] == "back" or e.get("out"):                                          # instanced, see step_backs
            continue
        cls = _class(cache, (HAUS + "Blueprints/BP_ParisHaus_" + e["piece"][2:]) if e["piece"].startswith("H_") else RUIN_KIT + "Blueprints/BP_BerlinRuin_" + e["piece"], missing)
        if cls is None:
            continue
        actor = pc.spawn(cls, e["x"], e["y"], e["z"], e["yaw"], "CITY_%s_%04d" % (e["piece"], i), pc.FOLDER + "City/" + e["kind"])
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        if comp is not None:
            comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*e["tint"], e["soot"]))
            if "desat" in e:
                comp.set_default_custom_primitive_data_float(4, e["desat"])
    tints = TINTS if data.get("round", 0) < 6 else [_grey(t) for t in TINTS]
    for i, e in enumerate(data["actors"]):
        if e.get("out"):
            continue
        cls = _class(cache, e["bp"], missing)
        if cls is None:
            continue
        label = "RES_" + e["label"] if e["kind"] == "Resources" else "CITY_%s_%04d" % (e["kind"], i)
        actor = pc.spawn(cls, e["x"], e["y"], e["z"], e["yaw"], label, pc.FOLDER + "City/" + e["kind"], e["scale"] if e["scale"] != 1.0 else None)
        if "tint" in e:
            comp = actor.get_component_by_class(unreal.StaticMeshComponent)
            for k, value in enumerate(tints[e["tint"]]):
                comp.set_default_custom_primitive_data_float(k, float(value))
    pc.MISSING.update(missing)
    pc.log("city: removed %d, ruins %d, actors %d, missing %s" % (removed, len(data["ruins"]), len(data["actors"]), sorted(missing)))


CHANNELS = [getattr(unreal.CollisionChannel, n) for n in dir(unreal.CollisionChannel) if n.startswith("ECC_") and not n.endswith("_MAX")]
TURN_ROOM = 160.0                                                             # a Tiger is 3.5 m from its middle to a corner; Unreal itself adds the class radius (2 m for a Tiger) to every box
MOVED = {"PAR_TOWER_GirderA_3": (-11400.0, -950.0, 5.0),                      # x, y, yaw.  Stood where a Tiger turns round below the stump and held it for good
         "PAR_TOWER_GirderA_1": (-3350.0, 600.0, 88.0),                      # these two narrowed the ways between a leg of the stump and the river
         "PAR_TOWER_GirderB_1": (-4000.0, -9800.0, 110.0),
         "PAR_TOWER_Tangle_1": (-9300.0, -8450.0, 20.0)}                       # with room to turn round it, the way north from the crown was only 7 m wide
RAIL_TIPS = [(5000.0, -3100.0, 460.0, 200.0, -250.0, 350.0), (5000.0, -4720.0, 460.0, 200.0, -250.0, 350.0)]      # north ends of the wreck's rails: a Tiger hung on one


# Between the catacombs' tanks and the north-west leg of the stump a Tiger had 5 to 6 m; one drove into the drums there, stood in their hole in the navmesh and found no way out.
STATION_LANE = [(-6175.0, -7050.0, 520.0, 60.0, -250.0, 350.0)]

# Barrels that harvesters could not empty (Player 1's field, Orsay) are rails now.  Turning them does not help: the cause is not the 180 degrees and is not known.
# Player 2's barrels worked; they are rails too, so that both fields stay worth the same.  A number instead of a name would turn the pile.
PILES = {"RES_metal_orsay_2": "Rails", "RES_metal_1_4": "Rails", "RES_metal_2_4": "Rails"}


def step_piles():
    """Turns or swaps metal at a place where a harvester got stuck.  Barrels held 1,630 to 2,280 metal in the test runs, rails 1,620 to 1,840."""
    for actor in [a for a in pc.all_actors() if a.get_actor_label() in PILES]:
        label, new = actor.get_actor_label(), PILES[actor.get_actor_label()]
        if not isinstance(new, str):
            actor.set_actor_rotation(pc.rot(new), False)
            pc.log("%s turned to %.0f" % (label, new))
            continue
        at, turn, folder = actor.get_actor_location(), actor.get_actor_rotation().yaw, str(actor.get_folder_path())
        old = actor.get_class().get_path_name().rsplit(".", 1)[0]
        path = old.rsplit("_", 1)[0] + "_" + new
        if path != old:
            pc.actors_sub().destroy_actor(actor)
            pc.spawn(unreal.EditorAssetLibrary.load_blueprint_class(path), at.x, at.y, at.z, turn, label, folder)
            pc.log("%s is now %s" % (label, path.rsplit("/", 1)[1]))


def step_turn_room():
    """After the packages: loose pieces that stop a tank get room to turn round them.  Infantry walks on as before; wrecks stay open to harvesters."""
    import paris_map_build as pm
    pc.clear_prefix("PNAV_TurnRoom")
    loose, wrecks = [], []
    for actor in pc.all_actors():
        label = actor.get_actor_label()
        if label in MOVED:
            x, y, yaw = MOVED[label]
            actor.set_actor_location_and_rotation(unreal.Vector(x, y, actor.get_actor_location().z), pc.rot(yaw), False, False)
        tower = label.startswith("PAR_TOWER_") and any(k in label for k in ("Girder", "Plates", "Tangle", "LiftCabin", "SpiralStair"))
        if not tower and not label.startswith(("CITY_Wrecks_", "MON_Obelisk")):
            continue
        for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
            if comp.static_mesh is None or comp.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION:
                continue
            box, tr = comp.static_mesh.get_bounding_box(), comp.get_world_transform()
            mid, size = tr.transform_location((box.min + box.max) * 0.5), tr.scale3d
            ex, ey = abs((box.max.x - box.min.x) * size.x) / 2.0 + TURN_ROOM, abs((box.max.y - box.min.y) * size.y) / 2.0 + TURN_ROOM
            (loose if tower else wrecks).append((mid.x, mid.y, ex, ey, mid.z - 250.0, mid.z + 350.0, tr.rotation.rotator().yaw))
    pm.nav_boxes("PNAV_TurnRoom_Tower", pm._meta_area("BP_NavArea_Paris_InfantryOnly", ("LightTank", "MediumTank", "HeavyTank")), loose)
    pm.nav_boxes("PNAV_TurnRoom_Wrecks", pm._meta_area("BP_NavArea_Paris_NoHeavy", ("MediumTank", "HeavyTank")), wrecks + RAIL_TIPS + STATION_LANE)


def step_gaps():
    """Round 7: slits between two ruins that a squad could pass and a tank could not are full of rubble now (list from gap_scan.py, field "fills")."""
    import paris_map_build as pm
    pc.clear_prefix("FILL_")
    pc.clear_prefix("PNAV_Fill")
    pc.clear_prefix("PNAV_Pocket")
    fills, boxes = _load().get("fills", []), []
    if not fills:
        return
    for kind in ("S", "Zinc"):
        sample = pc.spawn(unreal.EditorAssetLibrary.load_blueprint_class(HAUS + "Cover/BP_ParisHeap_" + kind), 0.0, 0.0, 5000.0, 0.0, "FILL_sample")
        body = sample.get_component_by_class(unreal.StaticMeshComponent)
        half = body.static_mesh.get_bounding_box().max.y
        mine = fills[0 if kind == "S" else 1::2]
        if mine:
            actor = pc.instance_actor("FILL_" + kind, pc.FOLDER + "City/back", body.static_mesh, [pc.transform(x, y, z - 20.0, yaw + 90.0, scale=max(0.55, min(1.2, (width * 50.0 + 70.0) / half))) for x, y, z, yaw, width in mine],
                                      cpd=_grey(BELT_HEAP))
            comp = actor.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
            comp.set_collision_profile_name(body.get_collision_profile_name())
            if str(body.get_collision_profile_name()) == "Custom":
                comp.set_collision_enabled(body.get_collision_enabled())
                comp.set_collision_object_type(body.get_collision_object_type())
                for channel in CHANNELS:
                    comp.set_collision_response_to_channel(channel, body.get_collision_response_to_channel(channel))
            comp.set_editor_property("can_ever_affect_navigation", False)
        pc.actors_sub().destroy_actor(sample)
    for x, y, z, yaw, width in fills:
        boxes.append((x, y, width * 50.0 + 40.0, 130.0, z - 200.0, z + 300.0, yaw))
    pm.nav_boxes("PNAV_Fill", unreal.NavArea_Null.static_class(), boxes)
    pockets = [(x, y, hx, hy, z - 250.0, z + 350.0) for x, y, hx, hy, z in _load().get("pockets", [])]      # courts that nobody can reach: no order may lead into them
    if pockets:
        pm.nav_boxes("PNAV_Pocket", unreal.NavArea_Null.static_class(), pockets)


def step_backs(ruins=None):
    """BACK_ party walls and court backs behind the avenue fronts: instances in three tints, no damage.  Collision like the kit's own
    Blueprints; navigation is blocked by the same boxes that those Blueprints carry (PNAV_Backs)."""
    import paris_map_build as pm
    pc.clear_prefix("BACK_")
    pc.clear_prefix("PNAV_Backs")
    walls = [e for e in (_load()["ruins"] if ruins is None else ruins) if e["kind"] == "back"]
    boxes = []
    for piece in sorted({e["piece"] for e in walls}):
        name = "ParisHaus_" + piece[2:]
        sample = pc.spawn(unreal.EditorAssetLibrary.load_blueprint_class(HAUS + "Blueprints/BP_" + name), 0.0, 0.0, 5000.0, 0.0, "BACK_sample")
        body = sample.get_component_by_class(unreal.StaticMeshComponent)
        profile = body.get_collision_profile_name()
        block = [(b.get_editor_property("relative_location"), b.get_unscaled_box_extent(), b.get_editor_property("relative_rotation").yaw)
                 for b in sample.get_components_by_class(unreal.BoxComponent) if b.get_name().startswith("NavBlock")]
        pc.log("%s: profile %s, %d navigation boxes" % (name, profile, len(block)))
        mine = [e for e in walls if e["piece"] == piece]
        for k, tint in enumerate(((1.02, 1.0, 0.97, 0.7), (0.92, 0.91, 0.89, 1.0), (1.10, 1.07, 1.02, 0.55))):
            tint = _grey(tint) if _load().get("round", 0) >= 6 else tint
            at = [pc.transform(e["x"], e["y"], e["z"], e["yaw"]) for e in mine[k::3]]
            if at:
                actor = pc.instance_actor("BACK_%s_%d" % (piece[2:], k), pc.FOLDER + "City/back", body.static_mesh, at, cpd=tint)
                comp = actor.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
                comp.set_collision_profile_name(profile)
                if str(profile) == "Custom":                                  # the name alone copies nothing: a back then stopped tanks that navigation led along it
                    comp.set_collision_enabled(body.get_collision_enabled())
                    comp.set_collision_object_type(body.get_collision_object_type())
                    for channel in CHANNELS:
                        comp.set_collision_response_to_channel(channel, body.get_collision_response_to_channel(channel))
                comp.set_editor_property("can_ever_affect_navigation", False)
        for e in mine:
            ca, sa = math.cos(math.radians(e["yaw"])), math.sin(math.radians(e["yaw"]))
            for o, x, turn in block:
                boxes.append((e["x"] + o.x * ca - o.y * sa, e["y"] + o.x * sa + o.y * ca, x.x, x.y, e["z"] + o.z - x.z, e["z"] + o.z + x.z, e["yaw"] + turn))
        pc.actors_sub().destroy_actor(sample)
    pc.clear_prefix("YARD_")
    if ruins is None and _load().get("yards"):                               # small things in the courts: only seen
        items = _load()["yards"]
        _instances("YARD_", [e for e in items if "Remnant" not in e[0]], pc.FOLDER + "City/back")
        _instances("YARD_Low_", [e for e in items if "Remnant" in e[0]], pc.FOLDER + "City/back", shadow=False)
    if boxes:
        pm.nav_boxes("PNAV_Backs", unreal.NavArea_Null.static_class(), boxes)
    pc.log("backs %d in instances" % len(walls))


BELT_WALL, BELT_HEAP = (0.75, 0.72, 0.67, 1.0), (0.55, 0.52, 0.48, 1.1)      # darker than the city: pale heaps drew the eye from above


def _instances(prefix, items, folder, material=None, shadow=True):
    groups, missing, late = {}, set(), _load().get("round", 0) >= 6
    wall, heap = (_grey(BELT_WALL), _grey(BELT_HEAP)) if late else (BELT_WALL, BELT_HEAP)
    skirt = (0.36 if prefix.startswith("BELT") else 0.46) if late else 0.58            # pale skirts lay round the walls like islands
    tints = [_grey(t) for t in TINTS] if late else TINTS
    for entry in items:
        groups.setdefault((entry[0], entry[6] if len(entry) > 6 else 0), []).append(entry)
    for (name, bucket), entries in sorted(groups.items()):
        mesh = unreal.load_asset(name)
        if mesh is None:
            missing.add(name)
            continue
        foot = "/Footprints/" in name
        actor = pc.instance_actor("%s%s_%d" % (prefix, name.rsplit("/", 1)[1].replace("SM_Berlin", "").replace("SM_Paris", "P"), bucket), folder, mesh,
                                  [pc.transform(e[1], e[2], e[3], e[4], *(e[7:9] if len(e) > 8 else (0.0, 0.0)), scale=e[5]) for e in entries],
                                  collision=False, material=material if foot and "BerlinFoot" in name or "DebrisBed" in name else None, cpd=[skirt * v for v in tints[bucket][:3]] + list(tints[bucket][3:]) if foot else heap if "Heap" in name or "DebrisBed" in name else wall)
        comp = actor.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
        comp.set_editor_property("cast_shadow", shadow and not foot)
        if _load().get("round", 0) >= 8 and "/Streets/" in name or "RoofFall" in name or prefix.startswith("RIM"):       # a player's camera (arm 52 m, 52 degrees down) sees 107 m at most; the set cameras of the cinematics see further
            small = any(k in name for k in ("Debris_", "Remnant_Stones", "Remnant_Wood", "Remnant_Iron")) or prefix.startswith("RIM")
            comp.set_cull_distances(*((14000, 17000) if small else (26000, 32000)))
    pc.MISSING.update(missing)
    pc.log("%s: %d in %d components, missing %s" % (prefix, len(items), len(groups), sorted(missing)))


def step_feet_and_belt():
    pc.require_map()
    data = _load()
    pc.clear_prefix("FOOT_")
    pc.clear_prefix("BELT_")
    dust = unreal.load_asset(RUIN_KIT + "Materials/MI_BerlinRuin_Rubble_Foot")
    _instances("FOOT_", [[(HAUS if f[0].startswith("SM_Paris") else RUIN_KIT) + "Footprints/" + f[0]] + f[1:] for f in data["feet"]], pc.FOLDER + "City/Footprints", dust)
    river = [e for e in data["belt"] if data.get("round", 0) >= 8 and "SM_PSeine_" in e[0]]      # the steel of the Seine kit has no usage flag for instances: plain actors
    for k, e in enumerate(river):
        actor = pc.spawn(unreal.StaticMeshActor, e[1], e[2], e[3], e[4], "BELT_River_%d" % k, pc.FOLDER + "Belt")
        comp = actor.static_mesh_component
        comp.set_static_mesh(unreal.load_asset(e[0]))
        comp.set_collision_profile_name("NoCollision")
        comp.set_editor_property("can_ever_affect_navigation", False)
    data = dict(data, belt=[e for e in data["belt"] if e not in river])
    first = lambda e: max(abs(e[1]) - 22500.0, abs(e[2]) - 35000.0) < 4300.0
    _instances("BELT_", [e for e in data["belt"] if first(e)], pc.FOLDER + "Belt", dust)
    _instances("BELT_Far_", [e for e in data["belt"] if not first(e)], pc.FOLDER + "Belt", dust, shadow=False)     # only the first row throws shadows
    pc.clear_prefix("KERB_")
    pc.instance_actor("KERB_Stones", pc.FOLDER + "City/Kerbs", unreal.load_asset("/Engine/BasicShapes/Cube"),
                      [unreal.Transform(unreal.Vector(x, y, z + 2.0), unreal.Rotator(0.0, 0.0, yaw), unreal.Vector(1.94, 0.24, 0.2)) for x, y, z, yaw in data["kerbs"]],
                      collision=False, material=unreal.load_asset(pc.ASSETS + "/MI_Paris_Kerb"))
    pc.log("kerb stones %d" % len(data["kerbs"]))


def step_roads_and_ends():
    """ROAD_ meshes of the avenues and quays (paris_roads_gen.py) and END_, the fallen bridges that close the river. Both only seen."""
    pc.require_map()
    data = _load()
    if os.environ.get("PARIS_NOSAVE"):                                       # a trial has the road meshes of the saved map
        with open(pc.WORK + "gen_r7a/Coop_Paris_dress.json") as handle:
            saved = json.load(handle)["roads"]
        data["roads"] = saved + [r for r in data["roads"] if r["name"] not in {q["name"] for q in saved}]
    pc.clear_prefix("ROAD_")
    pc.clear_prefix("END_")
    for r in data["roads"]:
        mesh = unreal.load_asset(pc.ASSETS + "/Roads/Meshes/" + r["name"])
        if mesh is None:
            pc.MISSING.add(r["name"])
            continue
        actor = pc.spawn(unreal.StaticMeshActor, *r["at"], 0.0, "ROAD_" + r["name"][13:], pc.FOLDER + "Roads")
        comp = actor.static_mesh_component
        comp.set_static_mesh(mesh)
        comp.set_collision_profile_name("NoCollision")
        for key, value in (("can_ever_affect_navigation", False), ("cast_shadow", False), ("receives_decals", True)):
            comp.set_editor_property(key, value)
    groups, seventh, bridges = {}, data.get("round", 0) >= 7, 0
    for name, x, y, z, pitch, yaw, scale in data["ends"]:
        if seventh and "Concorde" in name:                                     # its road material has no usage flag for instances and other maps share the parent: eight plain actors
            actor = pc.spawn(unreal.StaticMeshActor, x, y, z, yaw, "END_Bridge_%s_%d" % (name.rsplit("_", 1)[1], bridges), pc.FOLDER + "Belt")
            actor.set_actor_rotation(unreal.Rotator(pitch=pitch, yaw=yaw, roll=0.0), False)
            comp = actor.static_mesh_component
            comp.set_static_mesh(unreal.load_asset(name))
            comp.set_collision_profile_name("NoCollision")
            comp.set_editor_property("can_ever_affect_navigation", False)
            comp.set_mobility(unreal.ComponentMobility.STATIC)
            bridges += 1
            continue
        groups.setdefault(name, []).append(pc.transform(x, y, z, yaw, pitch, 0.0, scale))
    for name, at in sorted(groups.items()):
        mesh = unreal.load_asset(name)
        if mesh is None:
            pc.MISSING.add(name)
            continue
        actor = pc.instance_actor("END_" + name.rsplit("_", 2)[-2] + "_" + name.rsplit("_", 1)[-1], pc.FOLDER + "Belt", mesh, at, collision=False,
                                  material=unreal.load_asset(RUIN_KIT + "Materials/MI_BerlinRuin_Rubble_Foot") if "DebrisBed" in name else None,
                                  cpd=tuple(0.8 * v for v in _grey(BELT_HEAP)[:3]) + _grey(BELT_HEAP)[3:] if seventh else (0.50, 0.48, 0.45, 1.2) if "Haus" in name else None)
        actor.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent).set_editor_property("cast_shadow", "Structure" in name)
    pc.log("roads %d, river end pieces %d" % (len(data["roads"]), len(data["ends"])))


def step_barrel_fires():
    """The fire barrels of the Living package burn without the big smoke column on this map (set per actor, their Blueprint stays as it is)."""
    fire, count = unreal.load_asset(pc.ASSETS + "/NS_Paris_BarrelFire"), 0
    if fire is None:
        pc.MISSING.add("NS_Paris_BarrelFire")
        return
    for actor in pc.all_actors():
        if actor.get_class().get_name().startswith("BP_PAR_LIV_FireBarrel"):
            for comp in actor.get_components_by_class(unreal.NiagaraComponent):
                comp.set_asset(fire)
                count += 1
    pc.log("barrel fires %d" % count)


def step_monument():
    """MON_ the broken obelisk at the edge of player 2's yard: solid, closed to navigation, no damage."""
    import paris_map_build as pm
    pc.clear_prefix("MON_")
    pc.clear_prefix("PNAV_Obelisk")
    at, mesh = _load().get("obelisk"), unreal.load_asset(pc.ASSETS + "/Meshes/SM_Paris_ObeliskBroken")
    if at is None or mesh is None:
        if at is not None:
            pc.MISSING.add("SM_Paris_ObeliskBroken")
        return
    x, y, z, yaw = at
    actor = pc.spawn(unreal.StaticMeshActor, x, y, z, yaw, "MON_Obelisk", pc.FOLDER + "City")
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    comp.set_editor_property("can_ever_affect_navigation", False)
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    pm.nav_boxes("PNAV_Obelisk", unreal.NavArea_Null.static_class(), [(x, y, 290.0, 290.0, z - 50.0, z + 400.0, yaw), (x + 950.0 * c, y + 950.0 * s, 610.0, 190.0, z - 50.0, z + 250.0, yaw)])
    pc.log("obelisk at %s" % at)


def step_metro_edge():
    """Low rubble over the straight front edge of the station floor (its local X = 700). No collision: the rescue path runs over it."""
    pc.require_map()
    pc.clear_prefix("EDGE_")
    station = [a for a in pc.all_actors() if a.get_class().get_name() == "BP_ParisMetroStation_C"]
    if not station:
        pc.log("metro edge: no station on the map")
        return
    base, rng = station[0].get_actor_transform(), random.Random(12)
    for k, (mesh, step, height) in enumerate(((HAUS + "Meshes/SM_ParisHaus_Heap_S", 230.0, 0.13),
                                              ("/Game/RTS_Survival/Blueprints/Environment/Paris/Streets/Meshes/SM_Paris_Remnant_Stones", 170.0, 0.6))):
        asset = unreal.load_asset(mesh)
        size = asset.get_bounds().box_extent
        flat = 260.0 / max(size.x, size.y) if k == 0 else 1.0
        out, y = [], -760.0
        while y <= 760.0:
            s = rng.uniform(0.75, 1.15)
            at = base.transform_location(unreal.Vector(700.0 + rng.uniform(-50, 90), y, 0.0))
            out.append(unreal.Transform(unreal.Vector(at.x, at.y, at.z - 6.0), unreal.Rotator(0.0, 0.0, rng.uniform(0, 360)),
                                        unreal.Vector(flat * s, flat * s, height * s)))
            y += step * rng.uniform(0.7, 1.2)
        pc.instance_actor("EDGE_Metro_%d" % k, pc.FOLDER + "City/Rubble", asset, out, collision=False)
        pc.log("metro edge %s: %d, mesh half size %s" % (asset.get_name(), len(out), size))


def step_marks():
    """Decals point down: pitch -90, the yaw then spins them in plan."""
    pc.require_map()
    pc.clear_prefix("MARK_")
    cache, missing = {}, set()
    for i, e in enumerate(_load()["decals"]):
        if e["mat"] not in cache:
            cache[e["mat"]] = unreal.load_asset(e["mat"])
        if cache[e["mat"]] is None:
            missing.add(e["mat"])
            continue
        actor = pc.actors_sub().spawn_actor_from_class(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"] + 20.0), pc.rot(e["yaw"], -90.0))
        half = e["size"] / 2.0
        actor.decal.set_decal_material(cache[e["mat"]])
        actor.decal.set_editor_property("decal_size", unreal.Vector(160.0, half, half))
        actor.decal.set_editor_property("sort_order", {"manhole": 2, "crater": 0, "spill": 1}.get(e["kind"], 0))
        actor.decal.set_fade_screen_size(0.006)
        actor.set_actor_label("MARK_%s_%04d" % (e["kind"], i))
        actor.set_folder_path(pc.FOLDER + "Marks/" + e["kind"])
    pc.MISSING.update(missing)
    pc.log("marks placed, missing %s" % sorted(missing))


def step_rims():
    """RIM_ low rubble on the round edge of the three catacomb entrances: only seen.  Runs after the living package, whose things keep their places."""
    pc.require_map()
    pc.clear_prefix("RIM_")
    items = _load().get("rims", [])
    taken = [(a.get_actor_bounds(False)) for a in pc.actors_sub().get_all_level_actors() if a.get_actor_label().startswith(("PAR_LIVING_", "PAR_LIV2_", "PAR_ATMO_"))]
    taken = [(o, e) for o, e in taken if 1.0 < max(e.x, e.y) < 600.0]
    free = [e for e in items if not any(abs(e[1] - o.x) < x.x + 60.0 and abs(e[2] - o.y) < x.y + 60.0 for o, x in taken)]
    if free:
        _instances("RIM_", free, pc.FOLDER + "City/back")
    pc.log("rims %d, left out beside others' things %d" % (len(free), len(items) - len(free)))


def step_yard_rails():
    """Two rows of rails without collision on the tarred beds in the Soviet yard (paris_terrain_gen.yards)."""
    pc.require_map()
    pc.clear_prefix("YARD_Rail")                                              # not the whole YARD_: step_backs has already put the things in the courts there
    mesh = (unreal.load_asset(pc.ASSETS + "/Meshes/SM_Paris_YardTrack") if _load().get("round", 0) >= 8 else None) or unreal.load_asset("/Game/RTS_Survival/Meshes/Civilian/Rails/SM_RTS_Railway_Track_01")      # paris_ballast.py: the same track on dark ballast
    if mesh is None:
        pc.MISSING.add("SM_RTS_Railway_Track_01")
        return
    box, hq = mesh.get_bounding_box(), pc.feature("hq_soviet")["points"][0]
    size = (box.max.x - box.min.x, box.max.y - box.min.y)
    length, turn = max(size), 0.0 if size[0] > size[1] else -90.0
    slope, out = math.atan(0.12), []
    data = _load()
    deep = 0.75 if data.get("round", 0) >= 6 else 0.55                       # how much of the slab is under the ground
    if data.get("rail_wreck"):                                               # what hit the first track: bent rails, sleepers and lumps of the slab in the hole
        wreck, (wx, wy, wz, wyaw) = unreal.load_asset(pc.ASSETS + "/Meshes/SM_Paris_RailWreck"), data["rail_wreck"]
        if wreck is None:
            pc.MISSING.add("SM_Paris_RailWreck")
        else:
            actor = pc.spawn(unreal.StaticMeshActor, wx, wy, wz, wyaw, "YARD_RailWreck", pc.FOLDER + "City/Yards")
            comp = actor.static_mesh_component
            comp.set_static_mesh(wreck)
            comp.set_collision_profile_name("NoCollision")
            comp.set_editor_property("can_ever_affect_navigation", False)
    for off in (2300.0, 3000.0):
        s = -3700.0
        while s < 3700.0:
            x, y = s * math.cos(slope), s * math.sin(slope) + off
            if math.hypot(x, y) < 4700.0 and not (off < 2500.0 and -900.0 < s < 300.0):       # one stretch was torn out
                at = (hq[0] + x, hq[1] + y)
                out.append(pc.transform(at[0], at[1], pc.ground_z(*at) - box.min.z - deep * (box.max.z - box.min.z), math.degrees(slope) + turn))
            s += length
    actor = pc.instance_actor("YARD_Rails", pc.FOLDER + "City/Yards", mesh, out, collision=False)
    pc.log("yard rails %d, mesh %s" % (len(out), size))


def step_paving():
    """STRIP_ the old paving (blender/gen_yards.py, paris_yards_import.py): setts of player 2's square, the basin's rim, the slabs of the Soviet stands.  Only seen, nothing to stand on."""
    pc.clear_prefix("STRIP_")
    pc.clear_prefix("STONE_")
    if _load().get("round", 0) < 6:
        return
    with open("D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/yards/yards.json") as handle:
        pivots = json.load(handle)
    seine = "/Game/RTS_Survival/Blueprints/Environment/Paris/Seine/Materials/MI_PSeine_Stone"
    earth = {"DustColor": (0.052, 0.046, 0.038, 1.0)}                               # the brown of this ground, not plaster
    setts = (0.55, 0.60, (0.182, 0.164, 0.137, 1.0)) if _load()["round"] < 7 else (0.72, 0.72, (0.118, 0.107, 0.092, 1.0))      # round 7: half way to the ground, worn stone and no stitching
    pc.make_instance("MI_Paris_OldSetts", seine, {"SootAmount": setts[0], "DustAmount": setts[1]}, {"DustColor": setts[2]})
    if _load()["round"] < 8:
        pc.make_instance("MI_Paris_OldSlabs", seine, {"SootAmount": 0.92, "DustAmount": 0.60}, earth)
    else:                                                                              # cast concrete under coal smoke: colder and darker than the setts
        pc.make_instance("MI_Paris_OldSlabs", seine, {"SootAmount": 1.0, "DustAmount": 0.72}, {"DustColor": (0.036, 0.038, 0.041, 1.0)})
    for name, at in pivots.items():
        mesh = unreal.load_asset(pc.ASSETS + "/Meshes/" + name)
        actor = pc.spawn(unreal.StaticMeshActor, at[0], at[1], at[2], label="STRIP_" + name[len("SM_Paris_"):], folder=pc.FOLDER + "City/Yards")
        comp = actor.static_mesh_component
        comp.set_static_mesh(mesh)
        comp.set_material(0, unreal.load_asset(pc.ASSETS + ("/MI_Paris_OldSlabs" if "Slabs" in name or "Kerbs" in name else "/MI_Paris_OldSetts")))
        comp.set_collision_profile_name("NoCollision")
        comp.set_editor_property("can_ever_affect_navigation", False)
        comp.set_editor_property("cast_shadow", False)
        comp.set_mobility(unreal.ComponentMobility.STATIC)
    pc.log("old paving %s" % ", ".join(pivots))


def step_sludge():
    """The Seine kit's sludge sheets with my copy of their material (paris_sludge.py): no black blob that repeats on every tile."""
    mine, count = unreal.load_asset(pc.ASSETS + ("/MI_Paris_Sludge8" if _load().get("round", 0) >= 8 else "/MI_Paris_Sludge")), 0
    if _load().get("round", 0) < 6 or mine is None:
        return
    for actor in pc.all_actors():
        if not actor.get_actor_label().startswith("PAR_SEINEKIT"):
            continue
        for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
            for k in range(comp.get_num_materials()):
                if comp.get_material(k) and comp.get_material(k).get_name() in ("MI_PSeine_Sludge", "MI_Paris_Sludge"):
                    comp.set_material(k, mine)
                    count += 1
    pc.log("sludge sheets %d" % count)


def step_haze():
    """One faint sheet over each shaft. The purple over the Tower belongs to the mission's late turn. No engine fog."""
    pc.require_map()
    pc.clear_prefix("HAZE_")
    if not unreal.EditorAssetLibrary.does_asset_exist(pc.ASSETS + "/M_Paris_LowHaze"):
        pc.MISSING.add("M_Paris_LowHaze")
        return
    material = pc.make_instance("MI_Paris_LowHaze", pc.ASSETS + "/M_Paris_LowHaze", {"HazeOpacity": 0.12}, {"HazeColor": (0.060, 0.042, 0.066, 1.0)})
    for k, (x, y, z, r) in enumerate(_load()["haze"]):
        actor = pc.spawn(unreal.StaticMeshActor, x, y, z + 130.0, 0.0, "HAZE_%d" % k, pc.FOLDER + "Haze", [2.0 * r / 100.0, 2.0 * r / 100.0, 1.0])
        comp = actor.static_mesh_component
        comp.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"))
        comp.set_material(0, material)
        comp.set_collision_profile_name("NoCollision")
        comp.set_editor_property("translucency_sort_priority", -20)
        for key in ("can_ever_affect_navigation", "cast_shadow", "receives_decals", "affect_distance_field_lighting", "affect_dynamic_indirect_lighting"):
            comp.set_editor_property(key, False)
    pc.log("haze set")
