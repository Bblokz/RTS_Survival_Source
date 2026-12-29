"""Start-up script of BOTH games of a match on Coop_Paris (landmark_match.sh). The host shoots 60 real point hits of 4,000 at the Arc and the dome (240,000 before the reduction, six times the old health) and 60 at Chaillot;
both sides write every 10 s what they see of the eight landmarks: hidden, solid (a ray hits it), health, holes. The guest leaves and comes back through RuinFallProbe."""
import random, traceback
import unreal
NAMES = ("BP_Paris_ArcDeTriomphe", "BP_Paris_InvalidesDome", "BP_Paris_InvalidesWing_W", "BP_Paris_InvalidesWing_E", "BP_ParisLmk_Palais", "BP_ParisLmk_Orsay", "BP_ParisLmk_Chaillot", "BP_ParisLmk_Ecole")
SHOT_AT = ("BP_Paris_ArcDeTriomphe", "BP_Paris_InvalidesDome", "BP_ParisLmk_Chaillot")
HOST = "-BerlinHost" in unreal.SystemLibrary.get_command_line().split(); SIDE = "host" if HOST else "guest"
T = dict(next=0.0, clock=0.0, hits=0, world="", since=0.0, rnd=random.Random(11), faults=0)


def say(x): unreal.log_warning("ARCTEST %s %s" % (SIDE, x))


def world():
    for w in unreal.ObjectIterator(unreal.World):
        p = unreal.SystemLibrary.get_path_name(w)
        if p.startswith("/Game/RTS_Survival/Maps/COOP/Coop_Paris.") and unreal.GameplayStatics.get_player_controller(w, 0): return w, p
    return None, ""


def ray(a, side, w, up):
    c, e = a.get_actor_bounds(True)
    s = unreal.Vector(c.x + side[0] * (e.x + 800) + abs(side[1]) * w * e.x, c.y + side[1] * (e.y + 800) + abs(side[0]) * w * e.y, c.z + e.z * up); d = unreal.Vector(-side[0], -side[1], 0); best = None
    for m in a.get_components_by_class(unreal.StaticMeshComponent):
        r = m.line_trace_component(s, s + d * (2 * max(e.x, e.y) + 2000), False, False, False)
        if r and (best is None or (r[0] - s).length() < (best[0][0] - s).length()): best = (r, m)
    return s, d, best


def look(a):
    h = a.get_components_by_class(unreal.WallHoleDamageComponent); solid = 0
    if a.get_actor_enable_collision():
        for side in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            for w in (-.7, -.35, .35, .7): solid += ray(a, side, w, -.3)[2] is not None
    return "hidden=%d solid=%d/16 health=%.0f holes=%d" % (a.get_editor_property("hidden"), solid, a.get_editor_property("Health"), sum(c.get_hole_count() for c in h))


def shoot(a):
    for _ in range(30):
        s, d, best = ray(a, T["rnd"].choice(((1, 0), (-1, 0), (0, 1), (0, -1))), T["rnd"].uniform(-.8, .8), T["rnd"].uniform(-.8, .5))
        if best: break
    else: return
    p = best[0][0]; hit = unreal.HitResult(blocking_hit=True, location=p, impact_point=p, trace_start=s, trace_end=p + d * 100)
    unreal.GameplayStatics.apply_point_damage(a, 4000.0, d, hit, None, None, unreal.DamageType)


def tick(dt):
    T["clock"] += dt
    if T["faults"] > 5 or T["clock"] < T["next"]: return
    T["next"] = T["clock"] + 0.5
    try:
        w, p = world()
        if w is None:
            if T["world"]: say("LEFT the map"); T["world"] = ""
            return
        now = unreal.GameplayStatics.get_time_seconds(w)
        if not T["world"] or now < T.get("time", 0.0): say("ON THE MAP, world time %.0f" % now); T["world"], T["report"] = p, 0.0
        T["time"] = now
        found = {a.get_class().get_name()[:-2]: a for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.DestructableEnvActor) if a.get_class().get_name()[:-2] in NAMES} if now >= T["report"] or (HOST and T["hits"] < 60) else {}
        if HOST and now > 30 and T["hits"] < 60:
            for n in SHOT_AT: [shoot(found[n]) for _ in range(3)] if n in found else None
            T["hits"] += 3
            if T["hits"] == 60: say("ALL HITS DONE at %.0f" % now); T["report"] = 0.0
        if now >= T["report"]:
            T["report"] = now + 10.0
            for n in NAMES: say("SEES t=%.0f %s %s" % (now, n, look(found[n]) if n in found else "MISSING"))
    except Exception:      # noqa: BLE001
        T["faults"] += 1; say("FAULT " + traceback.format_exc())


unreal.register_slate_post_tick_callback(tick); say("ready")
