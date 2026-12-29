"""Scenes for vg_preview.py. Unreal frame, metres. Views: target, arm, pitch, yaw (0 = north, the player's view)."""
import math

import vg_preview as P

BY = 110


def turn(x, y, yaw):
    a = math.radians(yaw)
    return x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)


def bunker(state=0):
    P.ground()
    P.put("Bunker", "BunkerBody", yaw=BY)
    P.put("Bunker", ("BunkerShield", "BunkerOurs")[state], yaw=BY, glow=6.0 * state)
    import vg_places
    P.put_set(vg_places.bunker_banks(), yaw=BY)
    for k in range(2):
        x, y = turn(-2.2, -5.9 - 1.5 - 3 * k, BY)
        P.put("Bunker", "CableDuct", (x, y, 0), BY)
    x, y = turn(3.6, 5.6, BY)
    P.man((x, y, 0))
    lx, ly = turn(2.95, 3.7, BY)
    px, py = turn(3.4, 0.8, BY)
    return dict(views=dict(game=((-1, 0, 1), 30, 57, 0), near=((-1, 0, 1.5), 15, 45, 0), door=(turn(3, 1, BY) + (1.3,), 6.5, 42, 14), top=((0, 0, 2), 52, 57, 0), back=((0, 0, 1.5), 15, 45, 180)),
                lamps=[(lx, ly, 2.2, "amber", 60, 8), (px, py, 2.4, "amber", 40, 5)] if state else [])


def bunker1():
    return bunker(1)


def _place(n, state):
    import vg_places
    import guns_layout as L
    P.ground(kind="grass")
    s = vg_places.PLACES[n]()
    P.put_set(s["base"])
    if state < 2:
        P.put_set(s["sound"])
    P.put_set(s[("idle", "use", "ruin")[state]], glow=6.0)
    P.man((7, 0.6, 0))
    p = L.PLACES[n]["pads"]
    return dict(views=dict(game=((0, 0, 1), 30, 57, 0), pad=((p[0][0] + 2, p[0][1] + 5, 0.5), 14, 48, 0), store=((6, 4, 0.8), 13, 45, 0), wide=((0, 0, 1), 52, 57, 0)),
                lamps=[(x, y, z, "amber", 45, 7) for x, y, z in s["use"].lamps] if state == 1 else [])


for _n in (1, 2, 3):
    for _s in (0, 1, 2):
        globals()["place%d_%d" % (_n, _s)] = (lambda n=_n, s=_s: _place(n, s))


def works():
    """Every module of the atlas Works in rows."""
    import json
    P.ground(kind="soil")
    names = list(json.load(open(P.WORK + "atlas_Works.json"))["report"])
    for i, n in enumerate(names):
        P.put("Works", n, (-(i // 9) * 5.0, (i % 9 - 4) * 5.2, 0), 0 if n.startswith("Sign") else -90)
    return dict(views=dict(a=((-2.5, 0, 0), 18, 50, 0), b=((-12.5, 0, 0), 18, 50, 0), c=((-21, 0, 0), 18, 50, 0)))


def _post(state):
    P.ground()
    P.put("Tower", "PostTower", yaw=10)
    import vg_places
    P.put_set(vg_places.post_banks(), yaw=10)
    P.put("Tower", ("PostShield", "PostOurs")[state], yaw=10, glow=7.0)
    P.man((-6.0, 1.5, 0))
    h, c = turn(-2.7, 1.9, 10), turn(1.4, -1.4, 10)
    return dict(views=dict(game=((0, 0, 4), 30, 57, 0), hut=(turn(-2.5, 1.9, 10) + (1.2,), 7.5, 40, 8), cabin=(c + (16.5,), 11, 40, 20), low=((0, 0, 8), 26, 20, 25)),
                lamps=[(h[0], h[1], 2.2, "amber", 60, 8), (c[0], c[1], 17.4, "amber", 40, 5)] if state else [])


def post0():
    return _post(0)


def post1():
    return _post(1)


def machines():
    P.ground()
    P.put("Machines", "LocatorBase", (0, -7, 0), 160)
    P.put("Machines", "LocatorHorns", (0, -7, 1.9), 215)
    P.put("Machines", "SearchlightBase", (0, 0, 0), 10)
    P.put("Machines", "SearchlightYoke", (0, 0, 1.09), 200)
    P.put("Machines", "SearchlightHead", (0, 0, 2.21), 200, glow=2)
    P.put("Machines", "GeneratorTruck", (0.5, 7, 0), 235)
    P.man((-3, -3, 0))
    return dict(views=dict(a=((0, 0, 1), 16, 50, 0), locator=((0, -7, 1.6), 6, 35, 0), truck=((0.5, 7, 1.4), 7.5, 38, 0), light=((0, 0, 1.6), 6, 35, 0)))


def grave():
    """The four holes side by side: old places in V:/RR_Velbert/terrain/r5/start_in_game_40s.png."""
    import vg_places
    P.ground(kind="soil")
    for k, s in enumerate(vg_places.graves().values()):
        P.put_set(s, (0, -12 + 8 * k, 0))
    P.man((-3, 0, 0))
    return dict(views=dict(all=((0, 0, 0), 26, 57, 0), left=((0, -8, 0), 11, 50, 0), right=((0, 8, 0), 11, 50, 0), opened=((0, 20, 0), 9, 50, 0)))


def duds():
    """The four modules of the atlas Duds close by, and the graves from the usual height of 48 m."""
    import vg_places
    P.ground(kind="soil")
    for k, n in enumerate(("TailStand", "TailSmall", "TailTorn", "CookieOpen")):
        P.put("Duds", n, (0, -6 + 4 * k, 0), 60 if k < 2 else 100)
    for k, s in enumerate(vg_places.graves().values()):
        P.put_set(s, (30 + 9 * (k % 2), -14 + 7 * k, 0), (80, 40, -25, 10, 15)[k])
    P.man((-1, 9.5, 0))
    return dict(views=dict(two=((0, -4, 0.7), 5.2, 32, 0), other=((0, 4, 0.5), 5.6, 38, 0), graves=((33, 0, 0), 24, 57, 0), usual=((33, 0, 0), 50, 57, 0)))


def turns():
    """Which way round each piece reads best under the moon: eight yaws in steps of 45 degrees from left to right."""
    P.ground(kind="soil")
    for r, n in enumerate(("CookieOpen", "TailTorn", "TailSmall", "TailStand")):
        for k in range(8):
            P.put("Duds", n, (-7 + 4.5 * r, -14 + 4 * k, 0), 45 * k)
    return dict(views=dict(all=((0, 0, 0), 25, 57, 0)))


def stores():
    """Spent cases and sandbag walls close by and from the game camera."""
    P.ground(kind="grass")
    for k, n in enumerate(("CaseHeap", "CaseRack", "BagWall0", "BagWall1", "BagWall2")):
        P.put("Works", n, (0, -6.4 + 3.2 * k, 0), (30, -90, -90, -90, -90)[k])
    P.man((2.2, 0, 0))
    return dict(views=dict(cases=((0, -4.8, 0.3), 5, 42, 0), bags=((0, 3.2, 0.3), 7.5, 42, 0), far=((0, 0, 0.3), 15, 50, 0)))
