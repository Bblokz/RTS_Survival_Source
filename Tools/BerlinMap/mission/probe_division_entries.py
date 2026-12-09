"""Probe Ger_Berlin for the division entry points (2026-12-08): Reichstag bounds, the east rail line, player start,
mission manager, nav projection of candidate points. Read only; quits the editor when done.

    UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin
        -ExecCmds="py <this file>" -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nullrhi
Output lines start with DIVPROBE.
"""
import unreal

KEYS = ("reichstag", "ry_rail", "rail", "playerstart", "missionmanager", "mission_manager", "navmeshbounds",
        "enemycontroller", "train", "cameratour", "arrival", "startlocation", "rtsplayerstart")


def out(text):
    print("DIVPROBE " + text)


def world():
    return unreal.EditorLevelLibrary.get_editor_world()


def project(point, extent=800.0):
    loc = unreal.NavigationSystemV1.project_point_to_navigation(world(), point, None, None,
                                                               unreal.Vector(extent, extent, 2000.0))
    return loc


def spline_points(actor):
    for comp in actor.get_components_by_class(unreal.SplineComponent):
        count = comp.get_number_of_spline_points()
        pts = [comp.get_location_at_spline_point(i, unreal.SplineCoordinateSpace.WORLD) for i in range(count)]
        out("  spline %s %s points=%d" % (actor.get_actor_label(), comp.get_name(), count))
        for i, p in enumerate(pts):
            out("    p%d %.0f %.0f %.0f" % (i, p.x, p.y, p.z))


def main():
    actors = unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.Actor)
    out("actors=%d" % len(actors))
    for actor in actors:
        label = actor.get_actor_label()
        cls = actor.get_class().get_name()
        text = (label + " " + cls).lower()
        if not any(key in text for key in KEYS):
            continue
        if "decal" in text or "furniture" in text:
            continue
        loc = actor.get_actor_location()
        origin, extent = actor.get_actor_bounds(False)
        out("%s | %s | loc %.0f %.0f %.0f | yaw %.0f | bounds o %.0f %.0f ext %.0f %.0f %.0f" % (
            label, cls, loc.x, loc.y, loc.z, actor.get_actor_rotation().yaw, origin.x, origin.y, extent.x, extent.y,
            extent.z))
        if label.startswith("RY_Rail") or "roadspline" in cls.lower() and "rail" in label.lower():
            spline_points(actor)
        if "missionmanager" in cls.lower():
            try:
                settings = actor.get_editor_property("division_entry_settings")
                out("  has division_entry_settings: %s" % settings)
            except Exception as error:  # noqa: BLE001
                out("  no division_entry_settings (old DLL): %s" % error)

    # Candidate points: east edge on the rail line, west side of the Reichstag.
    for name, x, y in (("rail_edge", -10833, 48000), ("rail_edge2", -11500, 46000), ("rail_inner", -9000, 43000),
                       ("reich_west", 8100, -23500), ("reich_west2", 8100, -25000), ("reich_south", 1500, -15500),
                       ("reich_sw", 2500, -22000)):
        p = project(unreal.Vector(x, y, 0))
        out("candidate %s (%d,%d) -> %s" % (name, x, y, "NONE" if p is None else "%.0f %.0f %.0f" % (p.x, p.y, p.z)))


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
