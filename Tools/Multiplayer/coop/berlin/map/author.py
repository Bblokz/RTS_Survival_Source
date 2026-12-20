"""Step 4: mission content, markers, links and the map definition of Coop_Berlin. Safe to run again on the open map.
Values come from ../layout, ../ledger, ../definition and ../story. Encounters are filled by finish.py afterwards."""
import json

import unreal

BASE = "D:/UE5Projects/RTS_Survival/Source/Tools/Multiplayer/coop/berlin/"
PLACED = "D:/UE5Projects/RTS_Survival/Saved/Multiplayer/codex/berlin/land_placed.json"
ROOT = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin"
SOLO = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/"
A = unreal.CoopBerlinAuthoring
S = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
E = unreal.EditorAssetLibrary
W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
RENAME = {"RailYard": "RY_Strongpoint", "Church": "CHU_Strongpoint", "Harbour": "HBR_Strongpoint", "Boulevard": "BLV_Strongpoint"}
IDS = {"RT_HeavyTankBattalion": "MusterId", "BLV_SturmovikSorties": "SortieId"}
SOURCES = ["Arrival", "KeepHQ", "Patrols", "StayUndetected", "StopRunners", "ReachLeitturm", "HoldRelay", "ResponseForce",
           "Counterattack", "RailYard", "RaidReichstag", "ForgeStation", "CellarPeople", "DemeterPod", "Ju52Crash",
           "FieldHospital", "SupplyPoint"]
PROBLEMS = []


def read(name):
    with open(BASE + name, encoding="utf-8") as handle:
        return json.load(handle)


def put(target, path, text):
    problem = A.set_text(target, path, text)
    if problem:
        PROBLEMS.append("%s.%s: %s" % (target.get_name(), path, problem))


def ground(x, y):
    height = A.ground_height(W, unreal.Vector2D(x, y))
    return height[0] if isinstance(height, tuple) else height


def copy_assets():
    pairs = [(SOLO + "IntroMission/BP_SovietCargoTrain", "/DataAssets/Train/BP_SovietCargoTrain"),
             (SOLO + "Berlin/DataAssets/LS_Berlin_SturmovikTakeOff", "/Films/LS_Berlin_SturmovikTakeOff")]
    for mesh in ("T3476", "KV1E", "IS2"):
        pairs.append((SOLO + "IntroMission/CargoTrain/SM_CargoTank_" + mesh, "/DataAssets/Train/SM_CargoTank_" + mesh))
    for source, target in pairs:
        if not E.does_asset_exist(ROOT + target):
            print("copy", source, bool(E.duplicate_asset(source, ROOT + target)))
    film = unreal.load_asset(ROOT + "/Films/LS_Berlin_SturmovikTakeOff")
    film.set_playback_end_seconds(9.0)
    for _, target in pairs:
        E.save_asset(ROOT + target, False)


def enemy_data():
    """The air pads, the runway and the tank muster read their own data asset; strip.py cleared the solo ones."""
    labels = actor_by_label()
    classes = {a.get_class().get_name(): a for a in labels.values()}
    for kind, name, asset in (("EnemyAirPatrolBase", "PatrolData", "AirPatrols"),
                              ("EnemyBattalionMuster", "MusterData", "HeavyTankBattalion"),
                              ("EnemyRunwaySortieBase", "SortieData", "SturmovikSorties")):
        target = "%s/DataAssets/Enemy/DA_CoopBerlin_%s" % (ROOT, asset)
        if not E.does_asset_exist(target):
            print("copy", asset, bool(E.duplicate_asset(SOLO + "Berlin/DataAssets/DA_Berlin_" + asset, target)))
        made = unreal.load_asset(target)
        if name == "SortieData":
            # The co-op films show the first take-off to both players; the solo film must not start as well.
            film = ROOT + "/Films/LS_Berlin_SturmovikTakeOff.LS_Berlin_SturmovikTakeOff"
            put(made, "FirstTakeOffCinematic.Sequence", '"%s"' % film)
            put(made, "FirstTakeOffCinematic.bEnabled", "False")
        E.save_asset(target, False)
        put(classes[kind], name, '"%s"' % made.get_path_name())


def data_asset(name, class_name):
    path = ROOT + name
    if E.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.DataAssetFactory()
    kind = unreal.load_class(None, "/Script/RTS_Survival." + class_name)
    factory.set_editor_property("data_asset_class", kind)
    folder, short = path.rsplit("/", 1)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(short, folder, kind, factory)


def catalogues():
    made = []
    for name, kind, values in (
            ("/DataAssets/Arrival/DA_CoopBerlin_Arrival", "CoopBerlinArrival",
             {k: v["value"] for k, v in read("definition/definition.json")["Arrival"].items()}),
            ("/DataAssets/DA_CoopBerlin_Cues", "CoopCueCatalogue", read("story/cues.json")["properties"]),
            ("/Films/DA_CoopBerlin_Films", "CoopFilmCatalogue", read("story/films.json")["properties"])):
        asset = data_asset(name, kind)
        for path, text in values.items():
            put(asset, path, text)
        E.save_loaded_asset(asset, False)
        made.append(asset)
    return made


def actor_by_label():
    return {a.get_actor_label(): a for a in S.get_all_level_actors()}


def place(label, kind, x, y, z, yaw, tags, fresh=True):
    """Creates a marker actor again so a second run starts clean."""
    old = actor_by_label().get(label)
    if old is not None and fresh:
        S.destroy_actor(old)
    actor = S.spawn_actor_from_class(kind, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    actor.set_actor_label(label)
    actor.tags = [unreal.Name(t) for t in tags]
    actor.set_folder_path("Coop")
    return actor


def turn(x, y, z, yaw):
    return unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw), unreal.Vector(1, 1, 1))


def update(layout, spots):
    """The placed copy only adds ground heights; positions may have moved in the layout since land.py wrote it."""
    for part, placed in spots.items():
        for name, value in layout[part].items():
            old = placed.get(name)
            if not isinstance(value, dict) or not isinstance(old, dict) or "z" not in old:
                placed[name] = value if name == "volume" else placed.get(name, value)
            elif (old["x"], old["y"], old["yaw"]) != (value["x"], value["y"], value["yaw"]):
                print("moved", part, name, (old["x"], old["y"]), "->", (value["x"], value["y"]))
                old.update(x=value["x"], y=value["y"], yaw=value["yaw"], z=ground(value["x"], value["y"]))


def starts(layout, spots, actors):
    camera_height, lift = 100.0, 10.0
    for number in (1, 2):
        data = spots["start%d" % number]
        names = [n for n, v in data.items() if isinstance(v, dict) and "z" in v]
        hq = data["HQ"]
        root = place("Coop_Start_%d" % number, unreal.TargetPoint, hq["x"], hq["y"], hq["z"] + lift, hq["yaw"],
                     ["Coop.Start.%d" % number])
        for name in names:
            spot = data[name]
            height = spot["z"] + (camera_height if name == "Camera" else lift)
            A.add_marker(root, unreal.SceneComponent, name, turn(spot["x"], spot["y"], height, spot["yaw"]))
        camera = data["Camera"]
        label = "PlayerStart" if number == 1 else "PlayerStart_Coop2"
        person = actors.get(label) or place(label, unreal.PlayerStart, 0, 0, 0, 0, [])
        person.set_actor_location_and_rotation(unreal.Vector(camera["x"], camera["y"], camera["z"] + camera_height),
                                               unreal.Rotator(0, 0, camera["yaw"]), False, True)
        person.set_editor_property("player_start_tag", str(number))
        fields(number, data["field"], actors)


def fields(number, data, actors):
    """Two crystals of each crater become child actors of the field root, as the arrival code reads them."""
    x, y = data["Resource"]
    label = "Coop_Field_%d" % number
    old = actors.get(label)
    seats = {}
    for name in ("Harvest1", "Harvest2"):
        wanted = data[name] if number == 2 else data[name]
        for actor in S.get_all_level_actors():
            if actor.get_actor_label() == "COOP_" + wanted or actor.get_name() == wanted:
                seats[name] = (actor.get_class(), actor.get_actor_transform(), actor)
        if name not in seats and old is not None:
            for part in old.get_components_by_class(unreal.ChildActorComponent):
                if part.component_has_tag(name):
                    seats[name] = (part.get_editor_property("child_actor_class"), part.get_world_transform(), None)
    root = place(label, unreal.TargetPoint, x, y, ground(x, y), 0, ["Coop.Field.%d" % number])
    A.add_marker(root, unreal.SceneComponent, "Resource", turn(x, y, ground(x, y), 0))
    for name, (kind, transform, actor) in seats.items():
        part = A.add_marker(root, unreal.ChildActorComponent, name, transform)
        part.set_editor_property("child_actor_class", kind)
        part.set_world_transform(transform, False, True)
        if actor is not None:
            S.destroy_actor(actor)
    print(label, sorted(seats))


def home(spots):
    data = spots["soviet_home"]
    x0, y0, x1, y1 = data["volume"]
    centre = ((x0 + x1) / 2.0, (y0 + y1) / 2.0)
    root = place("Coop_SovietHome", unreal.TargetPoint, centre[0], centre[1], ground(*centre), 0, ["Coop.SovietHome"])
    box = A.add_marker(root, unreal.BoxComponent, "Volume", turn(centre[0], centre[1], 0, 0))
    box.set_box_extent(unreal.Vector((x1 - x0) / 2.0, (y1 - y0) / 2.0, data["z_half_extent"]), False)
    box.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    box.set_editor_property("can_ever_affect_navigation", False)
    for name in ("HQ", "Building", "Metal", "Radixite", "TrainerExit", "Defence"):
        spot = data[name]
        A.add_marker(root, unreal.SceneComponent, name, turn(spot["x"], spot["y"], spot["z"] + 10, spot["yaw"]))


def markers(layout):
    bay = layout["links"]["Coop.Forecourt"]["xy"]
    court = place("Coop_Forecourt", unreal.TriggerSphere, bay[0], bay[1], ground(*bay), 0, ["Coop.Forecourt"])
    court.get_component_by_class(unreal.SphereComponent).set_sphere_radius(layout["forecourt"]["radius"])
    posts = read("ledger/posts.json")
    for post in posts:
        x, y, z = post["loc"]
        place("COOP_POST_" + post["key"], unreal.TargetPoint, x, y, max(z, ground(x, y)), post["yaw"], post["tags"])
    return posts


def manager():
    kind = unreal.load_class(None, ROOT + "/BP_CoopMissionManager.BP_CoopMissionManager_C")
    actor = place("Coop_Manager", kind, 16042, 44744, 300, 0, ["Coop.Manager"])
    story = read("story/stages.json")
    for path, text in story["properties"].items():
        put(actor, path, text)
    for row in story["stages"]:
        short = row["package"].rsplit("/", 1)[1]
        stage = A.add_instanced(actor, "M_Stages", unreal.load_class(None, "%s.%s_C" % (row["package"], short)))
        for path, text in row["properties"].items():
            put(stage, path, text)
    return story["stages"]


def squads(layout):
    """Squads stand in for the lone soldiers, which the network layer cannot share. Copies keep the placed owner."""
    actors = actor_by_label()
    for label, actor in actors.items():
        if label.startswith("BP_Solo_Rus"):
            S.destroy_actor(actor)
    for data in layout["links"].values():
        if "copy" not in data:
            continue
        x, y = data["xy"]
        actor = actors.get(data["label"]) or S.duplicate_actor(actors[data["copy"]])
        actor.set_actor_label(data["label"])
        actor.set_actor_location(unreal.Vector(x, y, ground(x, y) + 50), False, True)
        actor.tags = []


def links(layout, posts):
    """One link per rule; every target also wears its key as a tag, as the enemy bridge and validator expect."""
    named = {a.get_name(): a for a in S.get_all_level_actors()}
    labelled = actor_by_label()
    root = place("Coop_Bindings", unreal.load_class(None, "/Script/RTS_Survival.CoopBerlinBindings"), 0, 0, 0, 0,
                 ["Coop.Bindings"])
    wanted = [(RENAME.get(k, k), v) for k, v in layout["links"].items()]
    lines, seen = [], {}
    for key, data in wanted:
        target = root if key == "Coop.Bindings" else (labelled.get(data.get("label")) or named.get(data["name"]) or
                                                      labelled.get(data["name"]) or labelled.get("COOP_" + data["name"]))
        if target is None:
            PROBLEMS.append("no actor for " + key)
            continue
        if target in seen:
            PROBLEMS.append("%s and %s share an actor" % (key, seen[target]))
        seen[target] = key
        tags = [str(t) for t in target.tags if str(t) not in RENAME]
        for tag in [key] + [t for t in data["tags"] if t not in RENAME]:
            if tag not in tags:
                tags.append(tag)
        target.tags = [unreal.Name(t) for t in tags]
        if key in IDS:
            put(target, IDS[key], key)
        lines.append('(Key="%s",Target="%s")' % (key, target.get_path_name()))
    for post in posts:
        lines.append('(Key="%s",Target="%s")' % (post["key"], labelled["COOP_POST_" + post["key"]].get_path_name()))
    put(root, "Definition", '"%s/DA_CoopBerlin_Map.DA_CoopBerlin_Map"' % ROOT)
    put(root, "Links", "(" + ",".join(lines) + ")")
    print("links", len(lines))


def routes(layout, spots):
    checked = layout["routes"]
    fronts = {n: spots["start%d" % n]["CentreLine"] for n in (1, 2)}
    result = []
    for row in read("ledger/routes.json"):
        points = checked.get(row["id"])
        if points is None:
            points = [p[:2] for p in row["legs"]]
            if row["endsAtSoloBase"]:
                points[-1] = [fronts[row["start"]]["x"], fronts[row["start"]]["y"]]
        legs = ",".join("(X=%.1f,Y=%.1f,Z=%.1f)" % (p[0], p[1], ground(p[0], p[1]) + 10) for p in points)
        result.append('(Id="%s",Legs=(%s))' % (row["id"], legs))
    return "(" + ",".join(result) + ")"


def definition(layout, spots, stages, posts, catalogue):
    asset = data_asset("/DA_CoopBerlin_Map", "CoopBerlinMap")
    values = {k: v["value"] for k, v in read("definition/definition.json")["Map"].items()}
    extra = "".join(',(Key="%s",ActorClass="/Script/Engine.TargetPoint",Components=(),ExpectedOwner=-1,Tag="%s",Children=())'
                    % (p["key"], p["key"]) for p in posts)
    values["Rules"] = values["Rules"].rstrip()[:-1] + extra + ")"
    values["Dependencies"] = values["Dependencies"].rstrip()[:-1] + "".join(
        ',"%s"' % a.get_path_name() for a in catalogue if a.get_path_name() not in values["Dependencies"]) + ")"
    values["Bounds"] = "(Min=(X=-26600,Y=-53000,Z=-4000),Max=(X=26600,Y=53420,Z=8000),IsValid=1)"
    values["Routes"] = routes(layout, spots)
    values["Stages"] = "(" + ",".join('(Id=%d,Asset="%s.%s_C")' % (r["id"], r["package"], r["package"].rsplit("/", 1)[1])
                                      for r in stages) + ")"
    values["ReviewedSources"] = "(" + ",".join('"Mission_Berlin_%s"' % n for n in SOURCES) + ")"
    values["Cues"] = '((Id=1,Asset="%s"))' % catalogue[1].get_path_name()
    for path, text in values.items():
        put(asset, path, text)
    E.save_loaded_asset(asset, False)


def run():
    layout, spots = read("layout/layout.json"), json.load(open(PLACED))
    update(layout, spots)
    copy_assets()
    enemy_data()
    catalogue = catalogues()
    actors = actor_by_label()
    starts(layout, spots, actors)
    home(spots)
    posts = markers(layout)
    stages = manager()
    definition(layout, spots, stages, posts, catalogue)
    squads(layout)
    links(layout, posts)
    print("problems", len(PROBLEMS))
    for line in PROBLEMS:
        print("  ", line[:300])


run()
