"""In the running game: `py cover_cost2.py <mode>` for the GPU probe: what the open growth costs, first with one site open, then with two.

all = skin, roots, thorns | noroots | thorns = no skin, no roots | none. The site's own canister, basket and briars stay in all four.
Views 0 to 2 one site, 3 to 5 two; views 0 and 3 are throw-aways: there the growth still spreads. STEPS = variants x repeats of the probe.
45 s of game time after an opening the game's clock almost stops, so that growth and timers stay as they are.
"""
import sys
import traceback

import unreal as u

GROWN, STEPS = 45.0, 12
S = sys.modules.setdefault("vel_dth_cost2", type(sys)("vel_dth_cost2"))        # lives on between the calls


def world():
    return next(p for p in u.ObjectIterator(u.PlayerController) if p.get_world() and not p.get_name().startswith("Default__")).get_world()


def parts(w):
    skin, roots, thorns = [], [], []
    for c in u.ObjectIterator(u.MeshComponent):
        owner = c.get_owner()
        if not owner or c.get_world() != w:
            continue
        kind = c.get_class().get_name()
        if kind == "VelbertDeathCover":
            skin.append(c)
        elif kind == "VelbertDeathRoots":
            roots.append(c)
        elif owner.get_class().get_name().startswith("PurpleDeath") and not (owner.get_class().get_name() == "PurpleDeathGround" and c == owner.root_component):
            thorns.append(c)
    return skin, roots, thorns


def watch(_):
    w = world()
    if u.GameplayStatics.get_time_seconds(w) - S.start > GROWN:
        u.unregister_slate_post_tick_callback(S.handle)
        u.GameplayStatics.set_global_time_dilation(w, .0001)
        S.stopped = True
        S.shown = [c for part in parts(w) for c in part if c.is_visible()]
        u.SystemLibrary.execute_console_command(w, "VEL.Death.Report")
        u.log("VELDTH cost: clock stopped at %.1f s, %d parts show" % (u.GameplayStatics.get_time_seconds(w), len(S.shown)))


def open_site(w, number):
    for c in getattr(S, "shown", []):                                         # as the game had it, before the clock runs again
        c.set_visibility(True)
    S.start, S.stopped, S.shown = u.GameplayStatics.get_time_seconds(w), False, []
    u.SystemLibrary.execute_console_command(w, "VEL.Death.Salvo %d" % number)
    u.GameplayStatics.set_global_time_dilation(w, 3.0)
    S.handle = u.register_slate_post_tick_callback(watch)


def main(mode):
    w = world()
    S.calls = getattr(S, "calls", 0) + 1
    if S.calls == 1:
        open_site(w, 1)
    elif S.calls == 3 * STEPS + 1:
        open_site(w, 2)
    skin, roots, thorns = parts(w)
    if S.stopped:
        for group, on in ((skin, mode in ("all", "noroots")), (roots, mode == "all"), (thorns, mode != "none")):
            for c in group:
                if c in S.shown:
                    c.set_visibility(on)
    count = lambda group: "%d of %d show, %d pieces" % (sum(c.is_visible() for c in group), len(group), sum(c.get_instance_count() for c in group if isinstance(c, u.InstancedStaticMeshComponent)))
    u.log("VELDTH cost call %d mode %s stopped %s: skin %s; roots %s; thorns %s" % (S.calls, mode, S.stopped, count(skin), count(roots), count(thorns)))


try:
    main(sys.argv[1])
except Exception:  # noqa: BLE001
    u.log("VELDTH cost mode ERROR " + traceback.format_exc())
