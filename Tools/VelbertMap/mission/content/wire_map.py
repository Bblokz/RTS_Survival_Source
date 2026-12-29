"""Hangs the mission into an open map: Missions[] with triggers, enemy director, starting resources, start camera. Used by the flat test map and,
through place.py, by Ger_Velbert. It saves nothing; the owner of the map does.

Safe to run again: a stage that is there keeps its object and only gets its trigger renewed.
"""
import unreal

import plan
import ue

LABEL = "VEL_MISSION_Manager"


def actors(world):
    return unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)


def find_manager(world):
    found = [a for a in actors(world) if isinstance(a, unreal.MissionManager)]
    if len(found) != 1:
        raise RuntimeError("expected one mission manager on the map, found %d" % len(found))
    return found[0]


def _trigger(mission, row, classes):
    if row["trigger"] == "none":
        return None
    if row["trigger"] == "after":
        trigger = unreal.new_object(unreal.MissionClassCompletedMissionTrigger, outer=mission)
        trigger.set_editor_property("mission_class_to_watch", classes[row["after"]])
        trigger.set_editor_property("also_trigger_when_failed", False)
        return trigger
    trigger = unreal.new_object(unreal.PlayerUnitsNearMissionTrigger, outer=mission)
    trigger.set_editor_property("centre_location", unreal.Vector(row["centre"][0], row["centre"][1], 0.0))
    trigger.set_editor_property("radius", float(row["radius"]))
    return trigger


def quiet_controller(world):
    """The mission orders Shield itself. Without a tree of its own the enemy controller reports an error at every start."""
    for controller in actors(world):
        if not controller.get_class().get_name().startswith("RTS_BP_EnemyController"):
            continue
        controller.modify()
        settings = controller.get_editor_property("m_enemy_ai_mission_settings")
        settings.set_editor_property("allow_unit_training", False)
        controller.set_editor_property("m_enemy_ai_mission_settings", settings)
        if controller.get_editor_property("m_stochastic_decision_tree") is None:
            controller.set_editor_property("m_stochastic_decision_tree", unreal.new_object(unreal.StochasticDecisionTree, outer=controller))
        return controller.get_name()
    raise RuntimeError("no enemy controller on the map")


def look_north(world):
    """The start camera looks north, so the headquarters lies at the lower side of the minimap: its start direction is South."""
    starts = [a for a in actors(world) if a.get_class().get_name() == "RTS_PLayerStart_C"]
    if len(starts) != 1:
        raise RuntimeError("expected one RTS_PLayerStart, found %d" % len(starts))
    starts[0].modify()
    starts[0].set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
    ue.put(starts[0], "MiniMapDirection", "South")
    return "start yaw %.0f, minimap %s" % (starts[0].get_actor_rotation().yaw, ue.TEXT.get_text(starts[0], "MiniMapDirection"))


def _compare(thing, names):
    made = thing.get_class()
    for name in names:
        here, wanted = ue.TEXT.get_text(thing, name), ue.TEXT.get_text(made, name)
        if here != wanted:
            ue.problem("%s: %s is %s on the map and %s in its class" % (thing.get_name(), name, here[:80], wanted[:80]))


def check_values(world, manager, rows):
    """The objects on the map must hold what their Blueprints hold; once a map was saved with an empty director."""
    directors = [a for a in actors(world) if isinstance(a, unreal.VelbertDirector)]
    if len(directors) != 1:
        ue.problem("expected one BP_VelbertDirector on the map, found %d" % len(directors))
    for director in directors:
        _compare(director, ("Tuning", "Layout", "Forces", "Checkpoints", "Cues", "Films"))
        if director.get_editor_property("tuning") is None:
            ue.problem("the director on the map has no tuning")
    for mission, row in zip(manager.get_editor_property("missions"), rows):
        _compare(mission, list(row["class"]) + [v["name"] for v in row["graph"].get("variables", [])])


def wire(world):
    rows = plan.stages()
    missing = [row["asset"] for row in rows if not ue.EAL.does_asset_exist(row["asset"])]
    if missing:
        raise RuntimeError("run content/build.sh first, there is no " + missing[0])
    classes = {row["suffix"]: unreal.load_asset(row["asset"]).generated_class() for row in rows}
    manager = find_manager(world)
    manager.modify()
    there = [m for m in manager.get_editor_property("missions") if m is not None]
    ours = []
    for row in rows:
        made = classes[row["suffix"]]
        mission = next((m for m in there if m.get_class() == made), None) or unreal.new_object(made, outer=manager)
        mission.set_editor_property("mission_trigger", _trigger(mission, row, classes))
        ours.append(mission)
    others = [m.get_class().get_name() for m in there if m not in ours]
    if others:
        ue.log("NOTE: taken out of Missions[]: %s" % others)       # test stages of the template
    manager.set_editor_property("missions", ours)
    for name, text in plan.read("map.json")["settings"].items():
        ue.put(manager, name, text)
    ue.log("enemy controller quiet: " + quiet_controller(world))
    ue.log(look_north(world))
    check_values(world, manager, rows)
    return describe(manager)


def describe(manager):
    out = []
    for mission in manager.get_editor_property("missions"):
        trigger = mission.get_editor_property("mission_trigger")
        text = "at the start" if trigger is None else trigger.get_class().get_name()
        if isinstance(trigger, unreal.MissionClassCompletedMissionTrigger):
            text = "after " + trigger.get_editor_property("mission_class_to_watch").get_name()
        out.append("%s %s" % (mission.get_class().get_name(), text))
    return out
