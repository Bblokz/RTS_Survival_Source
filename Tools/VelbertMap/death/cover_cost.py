"""In the running game: `py cover_cost.py <mode>` for the GPU probe: what the skin on the grown sites costs.

cover = the skin of round 7 | old = the growth's own tiles | bare = neither (the small plants stay in all three).
The first call tears all three canisters open; 45 s of game time later the game's clock almost stops, so that growth, timers and shape stay as they are.
Until then the numbers mean nothing: the first view of the probe has to be a throw-away.
"""
import sys
import traceback

import unreal as u

GROWN = 45.0
S = sys.modules.setdefault("vel_dth_cost", type(sys)("vel_dth_cost"))          # lives on between the calls


def world():
    return next(p for p in u.ObjectIterator(u.PlayerController) if p.get_world() and not p.get_name().startswith("Default__")).get_world()


def skins(w):
    parts = [c for c in u.ObjectIterator(u.InstancedStaticMeshComponent) if c.get_owner() and c.get_world() == w]
    return [c for c in parts if c.get_class().get_name() == "VelbertDeathCover"], [c for c in parts if c.get_owner().get_class().get_name() == "PurpleDeathGround"
                                                                                  and c == c.get_owner().root_component]


def watch(_):
    w = world()
    if u.GameplayStatics.get_time_seconds(w) - S.start > GROWN:
        u.unregister_slate_post_tick_callback(S.handle)
        u.GameplayStatics.set_global_time_dilation(w, .0001)
        S.stopped = True
        u.SystemLibrary.execute_console_command(w, "VEL.Death.Report")
        u.log("VELDTH cost: clock stopped at %.1f s" % u.GameplayStatics.get_time_seconds(w))


def main(mode):
    w = world()
    if not hasattr(S, "start"):
        S.start, S.stopped = u.GameplayStatics.get_time_seconds(w), False
        for k in (1, 2, 3):
            u.SystemLibrary.execute_console_command(w, "VEL.Death.Salvo %d" % k)
        u.GameplayStatics.set_global_time_dilation(w, 3.0)
        S.handle = u.register_slate_post_tick_callback(watch)
    cover, tiles = skins(w)
    if S.stopped:
        for c in cover:
            c.set_visibility(mode == "cover")
        for c in tiles:
            c.set_visibility(mode == "old")
    u.log("VELDTH cost mode %s stopped %s: covers %s tiles %s" % (mode, S.stopped, [(c.get_instance_count(), c.is_visible()) for c in cover],
                                                                [(c.get_instance_count(), c.is_visible()) for c in tiles]))


try:
    main(sys.argv[1])
except Exception:  # noqa: BLE001
    u.log("VELDTH cost mode ERROR " + traceback.format_exc())
