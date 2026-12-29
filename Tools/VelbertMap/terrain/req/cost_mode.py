"""In the running game, for run_game.sh cost: `py cost_mode.py all|noliving|nohaze|nodecals|dark`. Each mode starts from everything on and everything lit: lies 1, dummies 2, trains 1 (the dearest case); dark: as the match starts. Living things are only hidden and stand still; nothing is taken out."""
import sys
import traceback

import unreal as u

STORE = sys.modules.setdefault("vel_cost_mode", type(sys)("vel_cost_mode"))


def main(mode):
    have = getattr(STORE, "actors", None)
    if have is None:
        have = STORE.actors = [a for a in u.ObjectIterator(u.Actor) if "/Velbert/Living/" in a.get_class().get_path_name() and not a.get_name().startswith("Default__") and a.get_world()]
        STORE.world = next(p for p in u.ObjectIterator(u.PlayerController) if p.get_world() and not p.get_name().startswith("Default__")).get_world()
        STORE.ticks = [a.is_actor_tick_enabled() for a in have]
    off = mode == "noliving"
    lit = 0 if mode == "dark" else 1
    if lit != getattr(STORE, "lit", 0):
        STORE.lit, told = lit, []
        for a in [a for a in u.ObjectIterator(u.Actor) if a.get_world() == STORE.world and not a.get_name().startswith("Default__")]:
            for tag in a.get_editor_property("tags"):
                if str(tag).startswith("VEL_Lie_"):
                    a.call_method("SetVelbertState", args=(lit, True))
                elif str(tag).startswith("VEL_Dummy_"):
                    a.call_method("SetVelbertState", args=(2 * lit, True))
                elif str(tag).startswith("VEL_Train_"):
                    a.call_method("SetVelbertState", args=(lit, True))
                else:
                    continue
                told.append(str(tag))
        u.log("VELBERT_ states set to lit %d: %s" % (lit, sorted(told)))
    n = gone = 0
    for a, tick in zip(have, STORE.ticks):
        try:                                                     # a unit crushed it: once it is collected even is_valid() raises
            if u.SystemLibrary.is_valid(a):
                a.set_actor_hidden_in_game(off)
                a.set_actor_tick_enabled(tick and not off)
                n += 1
        except TypeError:
            gone += 1
    for flag, name in (("Translucency", "nohaze"), ("Decals", "nodecals")):
        u.SystemLibrary.execute_console_command(STORE.world, "ShowFlag.%s %d" % (flag, mode != name))
    lamps = sum(1 for c in u.ObjectIterator(u.LocalLightComponent) if c.get_world() == STORE.world and c.is_visible() and c.get_editor_property("intensity") > 0.0)
    u.log("VELBERT_ cost mode %s: %d lamps burn; %d living actors %s, %d gone, lies lit %d" % (mode, lamps, n, "hidden" if off else "shown", gone, lit))


try:
    main(sys.argv[1])
except Exception:  # noqa: BLE001
    u.log("VELBERT_ cost mode ERROR " + traceback.format_exc())
