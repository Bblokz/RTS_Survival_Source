"""Shared by test_logic.py and test_look.py: a small step machine in a throwaway editor on RTS_ToCopySmall. Never saves anything."""
import json
import sys
import traceback

import unreal as u

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/", "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity/"]
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/livingcity/shots/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/"
S = dict(t=0.0, mark=0.0, step="load", out={})


def log(*a): u.log("WARLCT " + " ".join(str(x) for x in a))
def editor(): return u.get_editor_subsystem(u.UnrealEditorSubsystem)
def go(step): S["step"], S["mark"] = step, S["t"]
def load(bp): return u.load_class(None, HOME + "%s.%s_C" % (bp, bp.split("/")[-1]))


def alive(a):
    try: return a is not None and u.SystemLibrary.is_valid(a)
    except Exception: return False      # noqa: BLE001


def ground(w, x, y):
    h = u.SystemLibrary.line_trace_single(w, u.Vector(x, y, 20000), u.Vector(x, y, -20000), u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], u.DrawDebugTrace.NONE, True); h = h.to_tuple() if h else None
    return h[4].z if h and h[0] else 0.0


def finish(name):
    json.dump(S["out"], open(OUT + name + ".json", "w"), indent=1, default=str); S["step"] = "done"; log("FINISHED"); u.SystemLibrary.quit_editor()


def drive(name, before_play, steps):
    """steps: {step: function(world, seconds in this step, delta)}. Starts Play after before_play() and goes to the step 'first'."""
    def tick(delta):
        S["t"] += delta; wait, step = S["t"] - S["mark"], S["step"]
        if step in ("busy", "done"): return
        try:
            w = editor().get_game_world()
            if step == "load":
                if wait > 12: S["step"] = "busy"; before_play(); go("placed")
            elif step == "placed":
                if wait > 5: u.get_editor_subsystem(u.LevelEditorSubsystem).editor_request_begin_play(); go("pie")
            elif step == "pie":
                if wait > 14 and w: u.GameplayStatics.set_game_paused(w, False); go("first")
                elif wait > 240: log("ERROR play never started"); finish(name)
            else: steps[step](w, wait, delta)
        except Exception:      # noqa: BLE001
            log("ERROR", step, traceback.format_exc()); finish(name)
    u.register_slate_post_tick_callback(tick)
