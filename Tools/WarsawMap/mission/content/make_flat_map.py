"""Makes Ger_Warschau_Flat, the playing field for headless runs: flat ground, the mission, and one actor for every WAR_ tag.

The map is made again from the template each time; nothing on it is worth keeping. Navigation is built afterwards (flat_nav.py),
because a commandlet cannot. The real Blueprints of the other packages stand there as soon as they exist, else a stand-in.
"""
import glob
import re
import sys
import traceback

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content")
import plan                     # noqa: E402
import ue                       # noqa: E402
import wire_map                 # noqa: E402

FLAT = plan.read("map.json")["flat"]
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
CUBE = "/Engine/BasicShapes/Cube"
CUBE_CM = 100.0
KEEP = ("RTS_BP_EnemyController_C", "BP_FogOfWar_Manager_C", "RTS_PLayerStart_C", "PlayerStart", "NavMeshBoundsVolume", "RecastNavMesh",
        "BP_MissionManager_C", "WorldSettings", "BlockingVolume", "AbstractNavData", "WorldDataLayers", "DirectionalLight", "SkyLight",
        "DefaultPhysicsVolume", "GameplayDebuggerPlayerManager", "Brush")
STATE_TAGS = re.compile(r"WAR_(MainGate|SecondWay|Weigh|Dump|Junction|PalmHouse|CIT_GunSpot|Silo_[1-4]|Pocket_(Brewery|Power|OldTown))$")
# Where a stand-in goes while the package that brings the real thing has not delivered its list.
FALLBACK = {"WAR_MainGate": "dz_breach", "WAR_SecondWay": "dz_breach_2", "WAR_Weigh": "weigh", "WAR_Dump": "dump", "WAR_Junction": "junction",
            "WAR_PalmHouse": "palmhouse", "WAR_Pocket_Brewery": "pocket_brewery", "WAR_Pocket_Power": "pocket_power",
            "WAR_Pocket_OldTown": "pocket_oldtown", "WAR_Silo_1": "vault", "WAR_Silo_2": "vault", "WAR_Silo_3": "vault", "WAR_Silo_4": "vault"}
YARD = "/Script/RTS_Survival.WarsawPocketYard"
STANDIN = "/Script/RTS_Survival.WarsawStandIn"


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def spawn(kind, x, y, z=0.0, yaw=0.0, label="", tags=()):
    actor = ACTORS.spawn_actor_from_class(kind, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
    if actor is None:
        raise RuntimeError("could not place " + label)
    actor.set_actor_label(label)
    if tags:
        actor.set_editor_property("tags", [unreal.Name(tag) for tag in tags])
    return actor


def open_template():
    unreal.EditorLoadingAndSavingUtils.load_map(FLAT["template"])
    if world().get_path_name().split(".")[0] != FLAT["template"]:
        raise RuntimeError("the template did not open")
    gone = [a for a in ACTORS.get_all_level_actors() if a.get_class().get_name() not in KEEP]
    for actor in gone:
        ACTORS.destroy_actor(actor)
    ue.log("flat map: %d actors of the template removed" % len(gone))


def lay_floor():
    """Tiles instead of one slab, so the navigation builds in small parts."""
    half, tile, thick = FLAT["half"], FLAT["tile"], 100.0
    cube, count = unreal.load_asset(CUBE), 0
    # One tile more on each side: the blocking volumes and the fog reach past the playable area.
    for column in range(-int(half[0] // tile) - 2, int(half[0] // tile) + 2):
        for row in range(-int(half[1] // tile) - 2, int(half[1] // tile) + 2):
            actor = spawn(unreal.StaticMeshActor, (column + 0.5) * tile, (row + 0.5) * tile, -thick / 2.0, label="FLAT_%d_%d" % (column, row))
            actor.set_actor_scale3d(unreal.Vector(tile / CUBE_CM, tile / CUBE_CM, thick / CUBE_CM))
            mesh = actor.static_mesh_component
            mesh.set_static_mesh(cube)
            # By profile: single channel answers are lost on loading, and vehicles only drive on what answers the landscape channel.
            mesh.set_collision_profile_name("GroundNoBuilding")
            count += 1
    return count


def _fit(actor, x, y, z, ex, ey, ez):
    actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
    extent, scale = actor.get_actor_bounds(False)[1], actor.get_actor_scale3d()
    actor.set_actor_scale3d(unreal.Vector(scale.x * ex / max(extent.x, 1.0), scale.y * ey / max(extent.y, 1.0), scale.z * ez / max(extent.z, 1.0)))
    actor.set_actor_location(unreal.Vector(x, y, z), False, False)


def fit_level_actors(points):
    (hx, hy), hq, wall = FLAT["half"], points["hq"], 600.0
    borders = [(-(hx + wall), 0.0, wall, hy + 2 * wall), (0.0, -(hy + wall), hx + 2 * wall, wall),
               (0.0, hy + wall, hx + 2 * wall, wall), (hx + wall, 0.0, wall, hy + 2 * wall)]
    seen = set()
    for actor in ACTORS.get_all_level_actors():
        name = actor.get_class().get_name()
        seen.add(name)
        if name == "BP_FogOfWar_Manager_C":
            actor.set_actor_location(unreal.Vector(0.0, 0.0, 100.0), False, False)
            actor.set_editor_property("map_extent", float(max(hx, hy)))
        elif name == "NavMeshBoundsVolume":
            _fit(actor, 0.0, 0.0, 0.0, hx + 200.0, hy + 200.0, 1000.0)
        elif name == "BlockingVolume" and borders:
            x, y, ex, ey = borders.pop()
            _fit(actor, x, y, 1500.0, ex, ey, 6000.0)
        elif name in ("RTS_PLayerStart_C", "PlayerStart"):
            actor.set_actor_location(unreal.Vector(hq[0], hq[1], 43.0 if name != "PlayerStart" else 100.0), False, False)
            actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, -90.0), False)
        elif name in ("RTS_BP_EnemyController_C", "BP_MissionManager_C"):
            actor.set_actor_location(unreal.Vector(hq[0] + 2500.0, hq[1], 1500.0), False, False)
    for name in ("BP_FogOfWar_Manager_C", "NavMeshBoundsVolume", "RTS_PLayerStart_C", "RTS_BP_EnemyController_C", "BP_MissionManager_C"):
        if name not in seen:
            ue.problem("the template has no " + name)


def delivered():
    """The rows of all packages that carry a tag the mission switches or asks for."""
    rows = []
    for path in sorted(glob.glob(plan.ROOT + "/Saved/Warsaw/*/placement.json")):
        for row in plan.read(path.replace("\\", "/")).get("actors", []):
            if any(STATE_TAGS.match(tag) for tag in row.get("tags", [])):
                rows.append(row)
    return rows


def _real_class(path):
    base = path.rsplit(".", 1)[0]
    if not ue.EAL.does_asset_exist(base):
        return None
    try:
        return ue.EAL.load_blueprint_class(base)
    except Exception:
        return None


def _stand_in(tag, x, y, yaw):
    is_yard = tag.startswith("WAR_Pocket_")
    actor = spawn(unreal.load_class(None, YARD if is_yard else STANDIN), x, y, yaw=yaw, label="STANDIN_" + tag, tags=[tag])
    if not is_yard:
        actor.get_component_by_class(unreal.StaticMeshComponent).set_static_mesh(unreal.load_asset(CUBE))
        return
    marks = [("Delivery", 0, 0)] + [("Defender", dx, dy) for dx, dy in ((1500, 1500), (1500, -1500), (-1500, 1500))]
    marks += [("GunMount", dx, 0) for dx in (-900, 900)] if tag.endswith("Power") else []
    for mark, dx, dy in marks:
        unreal.CoopBerlinAuthoring.add_marker(actor, unreal.SceneComponent, mark, unreal.Transform(location=unreal.Vector(x + dx, y + dy, 0.0)))


def place_tagged(points):
    done, real, standing = set(), 0, 0
    for row in delivered():
        tag = next(t for t in row["tags"] if STATE_TAGS.match(t))
        (x, y), kind = row["at"][:2], _real_class(row["class"])
        done.add(tag)
        if kind is None:
            _stand_in(tag, x, y, row.get("yaw", 0.0))
            standing += 1
            continue
        actor = spawn(kind, x, y, yaw=row.get("yaw", 0.0), label=row["label"], tags=row["tags"])
        for name, value in row.get("props", {}).items():
            is_asset = isinstance(value, str) and value.startswith("/Game/")
            actor.set_editor_property(name, unreal.load_asset(value) if is_asset else value)
        real += 1
    for tag, point in FALLBACK.items():
        if tag not in done:
            # Four silos share one point: next to each other, not inside each other.
            shift = 700.0 * int(tag[-1]) if "Silo" in tag else 0.0
            _stand_in(tag, points[point][0] + shift, points[point][1], 0.0)
            standing += 1
    ue.log("flat map: %d real actors, %d stand-ins" % (real, standing))


def main():
    points = plan.positions()[0]
    open_template()
    ue.log("flat map: %d floor tiles" % lay_floor())
    fit_level_actors(points)
    place_tagged(points)
    row = plan.read("placement.json")["actors"][0]
    spawn(ue.EAL.load_blueprint_class(row["class"].rsplit(".", 1)[0]), row["at"][0], row["at"][1], row["dz"], label=row["label"], tags=row["tags"])
    for line in wire_map.wire(world()):
        ue.log("mission " + line)
    if not unreal.EditorLoadingAndSavingUtils.save_map(world(), FLAT["map"]):
        ue.problem("the flat map was not saved")


try:
    main()
except Exception:
    ue.problem(traceback.format_exc())
ue.finish("flat map")
