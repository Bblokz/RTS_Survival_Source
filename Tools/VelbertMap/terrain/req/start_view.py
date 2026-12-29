"""Runs in the real game (run_game.sh start): presses start as the player does, takes the player's own view after 4, 10, 20 and 40 seconds, then without the fog of war, and ends the game.
Says where the camera stands and whether the fog of war knows the units. Changes nothing on disk but the pictures."""
import os
import unreal
OUT = "V:/RR_Velbert/terrain/%s/start_in_game" % os.environ.get("VELBERT_TAG", "r3a")
S = {"t": 0.0, "step": 0}
say = lambda text: unreal.log_warning("VELBERT_ " + text)
live = lambda cls: [o for o in unreal.ObjectIterator(cls) if "Default__" not in o.get_path_name() and "PersistentLevel" in o.get_path_name()]
v3 = lambda v: "(%.0f, %.0f, %.0f)" % (v.x, v.y, v.z)


def press_start(w):
    """Every map waits, paused, for the player's click on the start plate (UPlayerStartGameControl). Until then the clock stands at 0, no unit takes part in the fog and the view is the pawn's own place."""
    plates = unreal.WidgetLibrary.get_all_widgets_of_class(w, unreal.W_StartGameWidget, False)
    for plate in plates or []:
        try:
            plate.call_method("OnStartGameButtonClicked")                 # what the player's click calls
        except Exception as e:
            say("start plate: %s" % e)
    say("start plates pressed: %d, still paused: %s" % (len(plates or []), unreal.GameplayStatics.is_game_paused(w)))
    if unreal.GameplayStatics.is_game_paused(w):
        unreal.GameplayStatics.set_game_paused(w, False)
        say("PROBLEM the plate did not start the game, pause lifted by hand")


def look(w, text):
    for m in live(unreal.PlayerCameraManager):
        r = m.get_camera_rotation()
        pc = m.get_owning_player_controller() if hasattr(m, "get_owning_player_controller") else unreal.GameplayStatics.get_player_controller(w, 0)
        target = pc.get_view_target() if pc else None
        say("%s: %s yaw %.1f pitch %.1f at %s fov %.0f, view target %s" % (text, m.get_name(), r.yaw, r.pitch, v3(m.get_camera_location()), m.get_fov_angle(), target.get_name() if target else None))
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    if pawn:
        say("   pawn %s at %s yaw %.1f" % (pawn.get_name(), v3(pawn.get_actor_location()), pawn.get_actor_rotation().yaw))
        for c in pawn.get_components_by_class(unreal.CameraComponent):
            q = c.get_world_rotation()
            say("   camera component %s at %s yaw %.1f pitch %.1f active %s" % (c.get_name(), v3(c.get_world_location()), q.yaw, q.pitch, c.is_active()))


def shot(w, tail):
    look(w, "picture " + tail)
    unreal.SystemLibrary.execute_console_command(w, 'HighResShot 1600x900 filename="%s%s.png"' % (OUT, tail))


def fog_state(w):
    """Does the fog of war run, and whom does it know?"""
    for m in live(unreal.Actor):
        if m.get_class().get_name() != "BP_FogOfWar_Manager_C":
            continue
        row = []
        for key in ("map_extent", "render_target_size", "fow_tick_rate", "is_initialized", "is_started", "active_rt", "passive_rt", "niagara_draw", "fow_system", "post_process_material"):
            try:
                v = m.get_editor_property(key)
                row.append("%s=%s" % (key, v.get_name() if hasattr(v, "get_name") else v))
            except Exception as e:
                row.append("%s?" % key)
        say("fog manager at %s tick %s: %s" % (v3(m.get_actor_location()), m.is_actor_tick_enabled(), ", ".join(row)))
        for key in ("active_rt", "passive_rt"):
            try:
                unreal.RenderingLibrary.export_render_target(w, m.get_editor_property(key), os.path.dirname(OUT), "fog_" + key)
            except Exception as e:
                say("no export of %s: %s" % (key, e))
        for c in m.get_components_by_class(unreal.ActorComponent):
            say("   fog part %s %s active %s" % (c.get_class().get_name(), c.get_name(), c.is_active()))
    for c in live(unreal.FowComp):
        o = c.get_owner()
        say("   fow comp of %s at %s, hidden %s, radius %s" % (o.get_name(), v3(o.get_actor_location()), o.get_editor_property("hidden"), c.get_editor_property("vision_radius")) if o else "   fow comp without owner")


fog = lambda on: (lambda w: unreal.SystemLibrary.execute_console_command(w, "ShowFlag.PostProcessMaterial %d" % on))
STEPS = [(20.0, lambda w: look(w, "before the start")), (21.0, press_start)]
for _t in (4.0, 10.0, 20.0, 40.0):
    STEPS += [(21.0 + _t, lambda w, t=_t: shot(w, "_%02ds" % t))]
STEPS += [(62.0, fog_state), (63.0, fog(0)), (66.0, lambda w: shot(w, "_40s_no_fog")), (72.0, lambda w: unreal.SystemLibrary.execute_console_command(w, "quit"))]


def _tick(dt):
    S["t"] += dt
    if S["step"] >= len(STEPS) or S["t"] < STEPS[S["step"]][0]:
        return
    found = live(unreal.PlayerCameraManager)
    if not found:
        return
    S["step"] += 1
    try:
        STEPS[S["step"] - 1][1](found[-1])
    except Exception as e:
        say("step %d failed: %s" % (S["step"], e))


H = unreal.register_slate_post_tick_callback(_tick)
