"""Read back the Ger_Berlin division entry setup after a save. Read only; quits the editor."""
import unreal


def out(text):
    print("DIVVERIFY " + text)


def main():
    world = unreal.EditorLevelLibrary.get_editor_world()
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MissionDivisionEntryPoint):
        out("%s label=%s order=%d orders=%s waypoints=%d loc=%s problem_free=%s" % (
            actor.get_actor_label(), actor.get_editor_property("entry_label"), actor.get_editor_property("entry_order"),
            actor.get_editor_property("orders"), len(actor.get_editor_property("waypoints")),
            actor.get_actor_location(), True))
    for manager in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MissionManager):
        settings = manager.get_editor_property("division_entry_settings")
        tests = settings.get_editor_property("editor_test_divisions")
        out("manager %s enabled=%s clock=%s first=%.0f gap=%.0f tests=%d" % (
            manager.get_actor_label(), settings.get_editor_property("enable_division_entries"),
            settings.get_editor_property("clock_start"), settings.get_editor_property("first_division_delay_seconds"),
            settings.get_editor_property("seconds_between_divisions"), len(tests)))
        for division in tests:
            army = division.get_editor_property("army")
            out("  test %s vehicles=%d squads=%d" % (division.get_editor_property("display_name"),
                                                     len(army.get_editor_property("vehicles")),
                                                     len(army.get_editor_property("squads"))))
        out("director component %s" % manager.get_components_by_class(unreal.MissionDivisionEntryDirector))


WAIT_TICKS = 30
_STATE = {"ticks": 0, "handle": None}


def _on_tick(delta_seconds):
    _STATE["ticks"] += 1
    if _STATE["ticks"] < WAIT_TICKS:
        return
    unreal.unregister_slate_post_tick_callback(_STATE["handle"])
    try:
        main()
    except Exception as error:  # noqa: BLE001
        import traceback
        out("FAIL %s %s" % (error, traceback.format_exc()))
    out("DONE")
    unreal.SystemLibrary.quit_editor()


_STATE["handle"] = unreal.register_slate_post_tick_callback(_on_tick)
