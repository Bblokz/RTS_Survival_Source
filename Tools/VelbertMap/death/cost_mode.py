"""In the running game: `py cost_mode.py <mode>` for the GPU probe. shown | hidden (all actors of placement_r6.json) | lit (baskets burn) | grown (all three growths open). Hidden also hides the old baskets' successors: shown - hidden is the whole price of the package, not only what is new."""
import sys
import traceback

import unreal as u


def main(mode):
    world = next(p for p in u.ObjectIterator(u.PlayerController) if p.get_world() and not p.get_name().startswith("Default__")).get_world()
    mine = [a for a in u.ObjectIterator(u.Actor) if "/Velbert/Death/" in a.get_class().get_path_name() and not a.get_name().startswith("Default__") and a.get_world() == world]
    for a in mine:
        a.set_actor_hidden_in_game(mode == "hidden")
    if mode == "lit":
        for k in (1, 2, 3):
            u.SystemLibrary.execute_console_command(world, "VEL.Death.Light %d" % k)
    u.log("VELDTH cost mode %s: %d actors" % (mode, len(mine)))


try:
    main(sys.argv[1])
except Exception:  # noqa: BLE001
    u.log("VELDTH cost mode ERROR " + traceback.format_exc())
