"""Puts the living things on Ger_Velbert (editor side). V:/RR_Velbert/living/place.py hands run(world) to terrain's importer, after all other
packages. Reads V:/RR_Velbert/living/plan.json (plan.py). Can be run again: it removes its own actors (VEL_LIV_*) first. Saves nothing.

What was placed, moved aside or left out and why: V:/RR_Velbert/living/placed.json."""
import json
import math
import os
import sys

import unreal

TOOL = "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/"
sys.path[:0] = [p for p in (TOOL + "living", TOOL + "terrain") if p not in sys.path]
import kinds as K            # noqa: E402
import motion                # noqa: E402
import vel_common as pc      # noqa: E402

DROP = "V:/RR_Velbert/living/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Living/BP_VEL_LIV_"
PREFIX, FOLDER = "VEL_LIV_", "Velbert/living"
FIXED = ("Train", "FeltFlap", "FurnaceDrum", "WeldArc", "TarFire", "MillWheel", "TripHammer", "Forge", "ChainHoist", "TestEngine", "Bats", "WarmSteam", "DriftLeaves", "DriftFluff", "DriftAsh", "ChimneyCowl", "WindowLamp", "SearchBeam", "LocatorHorns", "Generator", "Shutter")
MISSION = ("VEL_Mill_", "VEL_Lie_", "VEL_Dummy_", "VEL_Train_", "VEL_Evacuation", "VEL_GunPlace_")


def load(name):
    path = HOME + name
    if os.environ.get("VEL_LIV_TRIAL"):                                         # pictures and tests on my own copy only: what stands ready for the next window
        trial = path.replace("/Living/", "/Living_Work/")
        path = trial if unreal.EditorAssetLibrary.does_asset_exist(trial) else path
    return unreal.EditorAssetLibrary.load_blueprint_class(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None


def look(values):
    visible, runs, sounds, effects, glow, soot = values
    s = unreal.VelbertLivingLook()
    for key, value in zip(("is_visible", "runs", "sounds", "has_effects", "glow", "soot"), values):
        s.set_editor_property(key, value)
    return s


def dress(actor, values):
    """Shows a look (visible, runs, sounds, effects, glow, soot) on the actor in the editor and in the saved map; the running game writes its own values over it. So nothing on the map is lit
    before its mission actor says so, in pictures as well."""
    visible, _runs, _sounds, effects, glow, soot = values
    for cls in (unreal.StaticMeshComponent, unreal.LightComponent, unreal.NiagaraComponent):
        for k in range(len(actor.get_components_by_class(cls))):
            part = lambda: actor.get_components_by_class(cls)[k]                      # noqa: E731, B023  asked anew: a changed property can rebuild the parts of a Blueprint actor
            if cls is unreal.StaticMeshComponent:
                for slot, value in (("GlowFrom", glow), ("GlowTo", glow), ("Soot", soot)):
                    part().set_default_custom_primitive_data_float(motion.SLOTS[slot], float(value))
                part().set_editor_property("visible", visible)
            elif cls is unreal.NiagaraComponent:
                part().set_editor_property("auto_activate", effects)                 # never hidden: the game only starts and stops it
                continue
            else:
                part().set_editor_property("visible", effects and visible)
            if part().get_editor_property("visible") != (visible if cls is unreal.StaticMeshComponent else effects and visible):
                raise RuntimeError("%s: %s does not take its look" % (actor.get_actor_label(), part().get_name()))


def blocked(world, x, y, z, radius):
    """Name of what stands here, or None. The ground itself does not count."""
    hits = unreal.SystemLibrary.sphere_trace_multi(world, unreal.Vector(x, y, z + radius + 45), unreal.Vector(x, y, z + radius + 46), radius, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True) or []
    for hit in hits:
        actor = hit.to_tuple()[9]
        if actor and not isinstance(actor, unreal.LandscapeProxy) and not actor.get_actor_label().startswith(PREFIX):
            return actor.get_actor_label()
    return None


def free_spot(world, x, y, radius):
    """The place itself or one up to 4 m beside it; None with the obstacle when all are taken."""
    what = None
    for d in (0, 200, 400):
        for k in range(1 if d == 0 else 8):
            px, py = x + d * math.cos(k * math.pi / 4), y + d * math.sin(k * math.pi / 4)
            what = blocked(world, px, py, pc.ground_z(px, py), radius)
            if what is None:
                return (px, py), None
    return None, what


def wall_of(world, house, y, z):
    """Point of the south wall of a house at this height, seen from the south."""
    x = house.get_actor_location().x
    for dy in (0, 90, -90, 180, -180, 270, -270):
        for dz in (0, 60, -50):
            hits = unreal.SystemLibrary.line_trace_multi(world, unreal.Vector(x - 1700, y + dy, z + dz), unreal.Vector(x + 300, y + dy, z + dz), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True) or []
            if not hits:
                continue
            data = hits[0].to_tuple()
            if data[9] == house and data[7].x < -0.8:
                return data[5]
    return None


def heights(items):
    """Shift between the plan's heights and the ground as it is: per host, so that felt stays on its wall."""
    hosts = {}
    for actor in pc.all_actors():
        for tag in actor.tags:
            if str(tag).startswith(MISSION):
                hosts[str(tag)] = actor
    return hosts


def run(world=None):
    world = world or pc.world()
    if not pc.LAYOUT:
        pc.load_layout()
    removed = pc.clear_prefix(PREFIX)
    plan = json.load(open(DROP + ("r7/plan.json" if os.environ.get("VEL_LIV_TRIAL") else "plan.json")))
    hosts, houses = heights(plan["items"]), {a.get_actor_label(): a for a in pc.all_actors()}
    classes, placed, left_out, moved = {}, [], [], 0
    for item in plan["items"]:
        name = item["kind"]
        if name not in classes:
            classes[name] = load(name)
        if classes[name] is None:
            left_out.append((item["label"], "no Blueprint"))
            continue
        x, y, z = item["at"]
        host = hosts.get(item.get("tag") or "")
        if item.get("tag") and host is None:
            left_out.append((item["label"], "no actor with tag " + item["tag"]))
            if name in ("MillWheel", "TripHammer", "FeltFlap", "TarFire", "FurnaceDrum", "WeldArc", "Forge"):
                continue                                                        # these hang on their host; the others stand on their own
        owner = None
        if "on_tag" in item or "on_label" in item:
            owner = machine(item, houses.values())
            if owner is None:
                left_out.append((item["label"], "no machine " + item.get("on_tag", item.get("on_label"))))
                continue
            spot, turn = owner.get_actor_location(), math.radians(owner.get_actor_rotation().yaw)      # where the machine really stands, not where the plan had it
            dx, dy = item.get("beside", (0.0, 0.0))
            x, y, z = spot.x + dx * math.cos(turn) - dy * math.sin(turn), spot.y + dx * math.sin(turn) + dy * math.cos(turn), spot.z + item["up"]
        elif name == "Shutter":
            house = houses.get(item["on_house"])
            point = wall_of(world, house, y, pc.ground_z(x, y) + item["height"]) if house else None
            if point is None:
                left_out.append((item["label"], "no wall of " + item["on_house"]))
                continue
            x, y, z = point.x - 3, point.y, point.z - 65
        elif item.get("house_at"):                                               # a place on a house of `village`, in the house's own space
            house = houses.get(item["on_house"])
            if house is None:
                left_out.append((item["label"], "no house " + item["on_house"]))
                continue
            point = unreal.MathLibrary.transform_location(house.get_actor_transform(), unreal.Vector(*[float(v) for v in item["house_at"]]))
            x, y, z = point.x, point.y, point.z
        elif item.get("over_ground"):
            z += pc.ground_z(x, y)
        elif item.get("wall"):
            z += (host.get_actor_location().z if host else 900.0) - 900.0
        else:
            if name not in FIXED:
                spot, what = free_spot(world, x, y, 70)
                if spot is None:
                    left_out.append((item["label"], "taken by " + str(what)))
                    continue
                moved += spot != (x, y)
                x, y = spot
            z = (pc.ground_z(x, y) if z is None else z) + item.get("dz", 0.0)
        actor = pc.spawn(classes[name], x, y, z, item["yaw"], item["label"], FOLDER)
        if name == "Train":                                                     # flat like the rails of `decoy`: at lie 2 the ground beside the hill's stair is 4 m lower
            actor.set_editor_property("ring_points", [unreal.Vector(p[0], p[1], 0.0) for p in item["ring"]])
            actor.set_editor_property("start_distance", float(item["start"]))
            actor.set_editor_property("derail_distance", float(item["derail"]))
            actor.tags = [unreal.Name(item["own_tag"])]
        elif item.get("tag"):
            actor.set_editor_property("follow_tag", unreal.Name(item["tag"]))
            table = K.looks(name, item["tag"])
            if table:
                actor.set_editor_property("look_per_host_state", {k: look(v) for k, v in table.items()})
                actor.set_editor_property("default_look", look(table[0]))          # until the host is found: as in its first state, so never lit by mistake
        if owner or item.get("on_house"):
            actor.set_editor_property("hangs_on", owner or houses[item["on_house"]])
        if name == "Train":
            dress(actor, (True, False, False, False, 0.0, 0.0))
        elif item.get("tag") and K.looks(name, item["tag"]):
            dress(actor, K.looks(name, item["tag"])[0])
        placed.append(dict(label=item["label"], at=[round(x, 1), round(y, 1), round(z, 1)], yaw=item["yaw"], tag=item.get("tag")))
    json.dump(dict(removed=removed, placed=placed, moved=moved, left_out=left_out), open(DROP + ("r7/placed.json" if os.environ.get("VEL_LIV_TRIAL") else "placed.json"), "w"), indent=1)
    pc.log("living: placed %d, moved aside %d, left out %d (%s), removed before %d" % (len(placed), moved, len(left_out), sorted({w for _l, w in left_out})[:6], removed))
    return placed


def machine(item, actors):
    """The machine of `guns` that my part replaces, or None; its still parts are hidden, not removed."""
    host = next((a for a in actors if ("on_tag" in item and unreal.Name(item["on_tag"]) in list(a.tags)) or ("on_label" in item and a.get_actor_label() == item["on_label"])), None)
    def still(part):                                                                 # asked anew each time: a changed property can rebuild the components of a Blueprint actor
        return next((c for c in host.get_components_by_class(unreal.StaticMeshComponent) if c.get_name().startswith(part)), None)
    for part in item.get("hides", ()) if host else ():
        if still(part) is None:
            raise RuntimeError("%s has no part %s" % (host.get_actor_label(), part))
        still(part).set_editor_property("cast_shadow", False)
        still(part).set_editor_property("visible", False)
        if still(part).get_editor_property("visible"):
            raise RuntimeError("%s: part %s cannot be hidden" % (host.get_actor_label(), part))
    return host


if __name__ == "__main__":
    pc.open_map()
    run()
