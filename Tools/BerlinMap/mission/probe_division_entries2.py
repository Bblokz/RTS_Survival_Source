"""Second probe: nav data actors and a nav grid around the Reichstag and the east rail line. Read only."""
import unreal


def out(text):
    print("DIVPROBE2 " + text)


def world():
    return unreal.EditorLevelLibrary.get_editor_world()


def main():
    navs = unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.RecastNavMesh)
    for nav in navs:
        out("nav %s agent_radius=%s" % (nav.get_actor_label(), nav.get_editor_property("agent_radius")))
    for nav in navs:
        hits = []
        for x in range(-1000, 17001, 1000):
            for y in range(-30000, -1999, 1000):
                if -11300 <= y <= -9000 + 10000 and False:
                    pass
                p = unreal.NavigationSystemV1.project_point_to_navigation(
                    world(), unreal.Vector(x, y, 0), nav, None, unreal.Vector(150, 150, 3000))
                if p is not None:
                    hits.append("%d,%d" % (x, y))
        out("REICH %s hits=%d %s" % (nav.get_actor_label(), len(hits), " ".join(hits)))
        hits = []
        for x in range(-16000, -4999, 1000):
            for y in range(36000, 51001, 1000):
                p = unreal.NavigationSystemV1.project_point_to_navigation(
                    world(), unreal.Vector(x, y, 0), nav, None, unreal.Vector(150, 150, 3000))
                if p is not None:
                    hits.append("%d,%d" % (x, y))
        out("RAIL %s hits=%d %s" % (nav.get_actor_label(), len(hits), " ".join(hits)))


WAIT_TICKS = 60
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
