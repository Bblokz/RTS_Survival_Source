"""Step 2: take the Berlin mission out of the menu copy (opens it). Safe to run again.

Deletes the mission manager, the mission's player start, every enemy placement and objective actor and every actor with
an RTS component (the Soviet garrison, base, towers and pits, the crewless German guns): left in, they would shoot the
menu battles' units and never be cleaned up. Sets the menu game mode and quiets the enemy controller like
the old desert menu setup did. Saves only the copy."""
import unreal

COPY = globals().get("MENU_COPY", "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame_Berlin")
GAME_MODE = "/Game/RTS_Survival/Blueprints/GameUI/StartGame/BP_GM_StartGame.BP_GM_StartGame_C"
DELETE_CLASSES = (
    "BP_MissionManager_C", "RTS_PLayerStart_C", "EnemyStrongpoint", "EnemyWaveSpawner", "BerlinReichstagPatrolRoute",
    "MissionDivisionEntryPoint", "EnemyAirPatrolBase", "EnemySupplyPointResponse", "EnemyBattalionMuster",
    "EnemyRunwaySortieBase", "BerlinForgeStation", "BP_SupplyPoint_TowerCrane_C", "BP_Berlin_RelayFlag_C",
    "BP_Berlin_RailRamp_Sabotage_C", "BP_Berlin_SwitchTower_Sabotage_C", "Note",
)
# Parts of units that may outlive their unit as separate level actors (child actor components' spawned actors).
UNIT_PART_MARKERS = ("Turret", "Rus_Weapon_", "Ger_Weapon_", "EmbeddedT_")
SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def is_mission_actor(actor):
    name = actor.get_class().get_name()
    if name in DELETE_CLASSES:
        return True
    placement = getattr(unreal, "EnemyPlacementActor", None)
    return placement is not None and isinstance(actor, placement)


def strip():
    deleted = {}
    for actor in SUBSYSTEM.get_all_level_actors():
        if is_mission_actor(actor) or actor.get_components_by_class(unreal.RTSComponent):
            name = actor.get_class().get_name()
            deleted[name] = deleted.get(name, 0) + 1
            SUBSYSTEM.destroy_actor(actor)
    for actor in SUBSYSTEM.get_all_level_actors():
        name = actor.get_class().get_name()
        if any(marker in name for marker in UNIT_PART_MARKERS) and not name.startswith("BP_Berlin"):
            deleted[name] = deleted.get(name, 0) + 1
            SUBSYSTEM.destroy_actor(actor)
    for name, count in sorted(deleted.items()):
        print("deleted %3d %s" % (count, name))
    print("actors left", len(SUBSYSTEM.get_all_level_actors()))


def menu_settings():
    settings = world().get_world_settings()
    settings.set_editor_property("default_game_mode", unreal.load_class(None, GAME_MODE))
    print("game mode", settings.get_editor_property("default_game_mode"))
    for actor in SUBSYSTEM.get_all_level_actors():
        if not actor.get_class().get_name().startswith("RTS_BP_EnemyController"):
            continue
        ai = actor.get_editor_property("m_enemy_ai_mission_settings")
        ai.set_editor_property("strategic_ai_thinking_start_condition",
                               unreal.EnemyStrategicAIThinkingStartCondition.START_AFTER_MISSION_TRIGGER)
        ai.set_editor_property("allow_unit_training", False)
        ai.set_editor_property("allow_direct_control_stochastic_decision_tree", False)
        ai.set_editor_property("allow_building", False)
        actor.set_editor_property("m_enemy_ai_mission_settings", ai)
        print("enemy controller quieted", actor.get_actor_label())


if world().get_path_name().split(".")[0] != COPY:
    unreal.EditorLoadingAndSavingUtils.load_map(COPY)
if world().get_path_name().split(".")[0] != COPY:
    print("REFUSED: open map is", world().get_path_name())
else:
    strip()
    menu_settings()
