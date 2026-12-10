"""Play test of BP_DOM_ClockTower in the throwaway editor (ct_editor_server.py, unit-test map RTS_ToCopySmall).

    python ct_cmd.py ct_play_test.py --timeout 300

Starts PIE and spawns the tower in the PIE world (nothing is saved), then:
  1. RingNow: the two bells swing (angles sampled each tick), the clock hands jump once, the peal ends and the bells
     return to rest. Strike check: each bell is at the end of its swing (|angle| near its amplitude) at its strike times.
  2. Point damage from the south into the north wall, 1,500 per hit: health stops at the 25 % floor, the three damage
     stages drop their tagged pieces (physics, detached), the shell takes holes.
  3. One hit of 10,000,000: health stays at the floor, the actor stays alive.
  4. After the settle time the dropped pieces are frozen and no longer collide.
Writes PASS / FAIL lines; the result file ends with OK only when every check passed.
"""
import math
import time

import unreal as u

BP = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/ClockTower/BP_DOM_ClockTower"
S = {"phase": "start", "t0": None, "samples": [], "checks": [], "hits": 0, "actor": None, "pie_asked": False}
TAGS = ["ClockTowerStage1", "ClockTowerStage2", "ClockTowerStage3"]


def les():
    return u.get_editor_subsystem(u.LevelEditorSubsystem)


def game_world():
    return u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()


PROGRESS = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/cmd_clocktower/progress.txt"
REAL_TIME_CAP = 240.0


def note(text):
    """Progress outside the result buffer, readable while the test runs."""
    with open(PROGRESS, "a", encoding="utf-8") as handle:
        handle.write("%.1f %s\n" % (time.time() - S["real0"], text))


def check(name, ok, detail=""):
    S["checks"].append((name, bool(ok), detail))
    print("%s %s %s" % ("PASS" if ok else "FAIL", name, detail))
    note("%s %s %s" % ("PASS" if ok else "FAIL", name, detail))


def comp(actor, name):
    for c in actor.get_components_by_class(u.SceneComponent):
        if c.get_name() == name:
            return c
    return None


def hand_quat(actor):
    """Plain floats: a struct read from a component can stay tied to the live value."""
    q = comp(actor, "MinuteE").get_editor_property("relative_rotation").quaternion()
    return (q.x, q.y, q.z, q.w)


def now(world):
    return u.GameplayStatics.get_time_seconds(world)


def hit(actor, world, damage, z, y):
    start = actor.get_actor_location() + u.Vector(-3000.0, y, z)
    point = actor.get_actor_location() + u.Vector(360.0, y, z)
    direction = (point - start).normal()
    info = u.HitResult(blocking_hit=True, location=point, impact_point=point, trace_start=start, trace_end=point)
    return u.GameplayStatics.apply_point_damage(actor, damage, direction, info, None, None, u.DamageType)


def spawn_in_pie(world):
    """Spawned straight into the PIE world: an editor-world spawn from a class divides by zero in a -nullrhi editor
    (the placement asks the viewport for a hit proxy)."""
    cls = S["cls"]                               # EditorAssetLibrary refuses to load while PIE runs
    return u.MissionMapTestLibrary.map_test_spawn_actor(world, cls, u.Vector(0.0, 0.0, 0.0), u.Rotator(0.0, 0.0, 0.0))


def tick():
    world = game_world()
    phase = S["phase"]
    if time.time() - S["real0"] > REAL_TIME_CAP and phase != "done":
        check("finished within %.0f s real time" % REAL_TIME_CAP, False, "stuck in phase %s, samples %d, hits %d" % (
            phase, len(S["samples"]), S["hits"]))
        les().editor_request_end_play()
        S["phase"] = "done"
        return False
    if phase == "start":
        if world is not None and not S["pie_asked"]:
            les().editor_request_end_play()          # a PIE left over from an earlier run
            return False
        if not S["pie_asked"]:
            S["cls"] = u.EditorAssetLibrary.load_blueprint_class(BP)
            if S["cls"] is None:
                check("Blueprint class loads", False)
                return True
            les().editor_request_begin_play()
            S["pie_asked"] = True
            S["wait"] = 0
            return False
        if world is None:
            S["wait"] += 1
            if S["wait"] > 3000:
                check("PIE started", False)
                return True
            return False
        S["wait"] += 1
        if S["wait"] < 60:                       # let PIE finish its first frames
            return False
        if u.GameplayStatics.is_game_paused(world):
            note("game was paused; unpausing")
            u.GameplayStatics.set_game_paused(world, False)
        note("time dilation %.2f" % u.GameplayStatics.get_global_time_dilation(world))
        a = spawn_in_pie(world)
        S["actor"] = a
        S["hand0"] = hand_quat(a)
        check("tower alive in PIE", a is not None, "health %.0f" % a.get_editor_property("health"))
        a.ring_now()
        S["t0"] = now(world)
        S["phase"] = "ring"
        return False
    if phase == "done":
        bad = [c for c in S["checks"] if not c[1]]
        print("RESULT %d checks, %d failed" % (len(S["checks"]), len(bad)))
        if bad:
            raise RuntimeError("failed: %s" % [c[0] for c in bad])
        return True
    a = S["actor"]
    if a is None or not u.SystemLibrary.is_valid(a):
        check("actor still valid", False, phase)
        return True
    t = now(world) - S["t0"]
    if phase == "ring":
        # ring time = t - pre-roll (3.35 s)
        bl = comp(a, "BellL").get_editor_property("relative_rotation")
        bm = comp(a, "BellM").get_editor_property("relative_rotation")
        S["samples"].append((t - 3.35, bl.roll, bm.roll, a.get_is_ringing()))
        if len(S["samples"]) % 200 == 1:
            note("ring t %.2f L %.1f M %.1f ringing %s" % (t - 3.35, bl.roll, bm.roll, a.get_is_ringing()))
        if t > 3.35 + 21.3 + 5.0 + 1.0:
            evaluate_ring(a)
            S["phase"] = "damage"
            S["t1"] = t
        return False
    if phase == "damage":
        if t - S["t1"] >= 0.25 * S["hits"] and S["hits"] < 12:
            z = 600.0 + 220.0 * S["hits"]
            y = -250.0 + 45.0 * S["hits"]
            dealt = hit(a, world, 1500.0, z, y)
            S["hits"] += 1
            print("hit %d dealt %.0f health %.0f stages %d" % (S["hits"], dealt, a.get_editor_property("health"),
                                                              a.get_damage_stages_reached()))
        if S["hits"] >= 12:
            evaluate_damage(a)
            hit(a, world, 1.0e7, 1500.0, 0.0)
            check("one 10M hit: health at floor", abs(a.get_editor_property("health") - 4000.0) < 1.0,
                  "health %.0f" % a.get_editor_property("health"))
            S["phase"] = "settle"
            S["t2"] = t
        return False
    if phase == "settle":
        if t - S["t2"] < 9.0:
            return False
        evaluate_settle(a)
        check("actor alive at the end", u.SystemLibrary.is_valid(a) and a.get_editor_property("health") > 0.0)
        les().editor_request_end_play()
        S["phase"] = "done"
        return False
    return True


def evaluate_ring(a):
    smp = S["samples"]
    check("ring samples", len(smp) > 100, "%d samples" % len(smp))
    peak_l = max(abs(s[1]) for s in smp if 0.0 <= s[0] <= 21.3)
    peak_m = max(abs(s[2]) for s in smp if 0.0 <= s[0] <= 21.3)
    check("bell L swings to its amplitude", 60.0 < peak_l <= 70.5, "peak %.1f" % peak_l)
    check("bell M swings to its amplitude", 65.0 < peak_m <= 75.5, "peak %.1f" % peak_m)
    early = [abs(s[1]) for s in smp if -3.35 <= s[0] < -2.9]
    check("swing grows from rest in the pre-roll", early and max(early) < 15.0, "max %.1f" % (max(early) if early else -1))
    # strike times: bell L at 0.06 + k * 1.675, bell M a quarter period later; the bell must be near an end of its swing
    worst = 0.0
    for first, idx, amp in ((0.06, 1, 70.0), (0.06 + 3.35 / 4, 2, 75.0)):
        k = 0
        while first + k * 1.675 <= 21.3:
            ts = first + k * 1.675
            near = min(smp, key=lambda s: abs(s[0] - ts))
            if abs(near[0] - ts) < 0.05:
                worst = max(worst, amp - abs(near[idx]))
            k += 1
    check("bells at the ends of their swing on every strike", worst < 3.0, "worst %.1f deg short of the end" % worst)
    last = smp[-1]
    check("peal over, bells back at rest", (not last[3]) and abs(last[1]) < 0.5 and abs(last[2]) < 0.5,
          "ringing %s L %.2f M %.2f" % (last[3], last[1], last[2]))
    q0, q1 = S["hand0"], hand_quat(a)
    dot = min(1.0, abs(sum(x * y for x, y in zip(q0, q1))))
    moved = math.degrees(2.0 * math.acos(dot))
    check("minute hand jumped once", 5.0 < moved < 7.0, "moved %.2f deg" % moved)


def evaluate_damage(a):
    health = a.get_editor_property("health")
    check("health stops at the 25 % floor", abs(health - 4000.0) < 1.0, "health %.0f" % health)
    check("three damage stages reached", a.get_damage_stages_reached() == 3, "%d" % a.get_damage_stages_reached())
    holes = a.get_components_by_class(u.WallHoleDamageComponent)[0]
    check("shell has holes", holes.get_hole_count() > 0, "holes %d, removed share %.3f" % (
        holes.get_hole_count(), holes.get_removed_face_share()))
    S["drops"] = {}
    for c in a.get_components_by_class(u.StaticMeshComponent):
        tags = [str(t) for t in c.get_editor_property("component_tags")]
        if any(t in TAGS for t in tags):
            S["drops"][c.get_name()] = (c, c.bounds.origin.z if hasattr(c, "bounds") else 0.0)
            check("piece %s falls" % c.get_name(), c.is_simulating_physics() and c.get_attach_parent() is None,
                  "sim %s parent %s" % (c.is_simulating_physics(), c.get_attach_parent()))
    check("six pieces tagged", len(S["drops"]) == 6, "%d" % len(S["drops"]))


def evaluate_settle(a):
    tower = a.get_actor_location()
    for name, (c, z0) in S["drops"].items():
        origin, _extent, _radius = u.SystemLibrary.get_component_bounds(c)
        z = origin.z
        ground = math.hypot(origin.x - tower.x, origin.y - tower.y)
        check("piece %s settled" % name, (not c.is_simulating_physics()) and
              c.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION,
              "centre z %.0f, %.1f m from the tower axis, visible %s" % (z, ground / 100.0, c.is_visible()))


S["real0"] = time.time()
open(PROGRESS, "w").close()
_defer = tick
