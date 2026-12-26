"""Throwaway-editor test of the whole Citadel on RTS_ToCopySmall (never saved). Launch through cit_test.sh.

nullrhi run: runtime setup, holes, health, both openings through every state, the seal on every navmesh.
CIT_PICS=1 (graphics card): both breaches before, during and after; CIT_MAP=/Game/...: then that map in the editor, read-only, both states.
Results: Saved/Warsaw/citadel/test/result.json (or result_gpu.json) and *.png
"""
import json
import math
import os

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/citadel/test/"
PLACE = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/citadel/placement.json"))["actors"]
CX, CY, BASE = 19500.0, -17000.0, 1200.0
PICS = os.environ.get("CIT_PICS", "0") == "1"
S = {"phase": "wait_load", "t": 0.0, "mark": 0.0, "log": [], "a": {}, "z": 0.0, "step": 0, "bad": []}
AP = 5700 * math.cos(math.radians(21))
GATE_B, WAY_B = 342, 126


def pol(b, r, t=0.0):
    a = math.radians(b)
    return r * math.cos(a) - t * math.sin(a), r * math.sin(a) + t * math.cos(a)


VAULT = (17900 - CX, -17600 - CY)
OUT = {"north gate": pol(GATE_B, 9000), "old town side": pol(WAY_B, 9000), "south": pol(180, 9000), "east": pol(54, 9000), "north west": pol(270, 9000)}
ISLAND = {"battery court": pol(18, 5000), "south court": pol(198, 3500), "north court": pol(342, 3500)}
#        name: (target x, y, z, yaw, pitch, distance, states)
VIEWS = {"warmup": (*pol(342, 5600), 400, 162, 50, 4500), "gate_out": (*pol(342, 5600), 400, 162, 50, 4500), "gate_in": (*pol(342, 5000), 400, -18, 52, 4200),
         "gate_far": (*pol(342, 6000), 0, 170, 50, 7000), "way_out": (*pol(126, 5500), 300, -54, 50, 4200), "way_in": (*pol(126, 5000), 300, 126, 52, 4200),
         "curtain_54": (*pol(54, 5400), 400, -126, 48, 3800), "curtain_in": (*pol(54, 5000), 400, 54, 50, 3800), "tip_306": (*pol(306, 7000), 400, 126, 48, 4200),
         "tip_broken": (*pol(234, 7200), 400, 54, 48, 3600), "battery": (*pol(18, 6000), 0, 18, 52, 3400), "barracks": (3100, 1600, 300, 0, 50, 4200),
         "inner": (300, -3000, 200, 0, 52, 4200), "court": (2000, 500, 0, 0, 55, 6000), "all": (0, 0, 0, 0, 58, 17000)}


def log(text):
    S["log"].append("%.1f %s" % (S["t"], text))
    unreal.log_warning("CITTEST " + str(text))


def check(ok, text):
    log(("ok   " if ok else "BAD  ") + text)
    if not ok:
        S["bad"].append(text)


def finish():
    log("RESULT " + ("OK" if not S["bad"] else "%d PROBLEMS: %s" % (len(S["bad"]), "; ".join(S["bad"]))))
    json.dump(S["log"], open(ROOT + ("result_gpu.json" if PICS else "result.json"), "w"), indent=1)
    S["phase"] = "done"
    unreal.SystemLibrary.quit_editor()


def eworld():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def gworld():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def building(w):
    try:
        return bool(unreal.NavigationSystemV1.is_navigation_being_built(w))
    except Exception:  # noqa: BLE001
        return False


def ground_z(w, x, y):
    hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else None


def place():
    w = eworld()
    acts = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    gz = [ground_z(w, *pol(b, r)) for b in range(0, 360, 30) for r in (0, 4000, 8500)]
    log("ground under the fort: %s" % sorted({round(z) if z is not None else None for z in gz}, key=lambda v: (v is None, v)))
    S["z"] = z0 = ground_z(w, 0, 0) or 0.0
    for v in acts.get_all_level_actors():
        n = v.get_class().get_name()
        if n in ("NavMeshBoundsVolume", "Landscape", "RTSLandscapeDivider"):
            o, e = v.get_actor_bounds(False)
            log("%s centre %.0f %.0f extent %.0f %.0f %.0f" % (n, o.x, o.y, e.x, e.y, e.z))
    missing = 0
    for row in PLACE:
        asset = unreal.load_asset(row["class"])
        if asset is None:
            missing += 1
            continue
        x, y = row["at"][0] - CX, row["at"][1] - CY
        z = z0 + (row["at"][2] - BASE if not row["ground"] else 0.0)
        a = acts.spawn_actor_from_object(asset, unreal.Vector(x, y, z), unreal.Rotator(0, 0, row["yaw"]))
        a.set_actor_label(row["label"])
        a.set_editor_property("tags", row["tags"] + ["CIT_" + row["label"][8:]])
    check(missing == 0, "placed %d of %d" % (len(PLACE) - missing, len(PLACE)))
    for k, short in enumerate(("MainGate", "SecondWay")):            # copies that start open: the checkpoint form
        a = acts.spawn_actor_from_object(unreal.load_asset(next(r["class"] for r in PLACE if r["label"].endswith(short))), unreal.Vector(-11000 + 0 * k, -9500 + 19000 * k, z0), unreal.Rotator(0, 0, 0))
        a.set_editor_property("start_state", unreal.WarsawCitadelOpeningState.OPEN)
        a.set_editor_property("tags", ["CIT_START_" + short])
    if PICS:
        cam = acts.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 0, 4000))
        cam.set_editor_property("tags", ["CIT_CAM"])
        cam.camera_component.set_editor_property("constrain_aspect_ratio", False)
        for a in acts.get_all_level_actors():
            n = a.get_class().get_name()
            if n == "DirectionalLight":
                c = a.light_component
                c.set_intensity(2.2)
                c.set_light_color(unreal.LinearColor(1.0, 0.95, 0.88, 1.0))
                a.set_actor_rotation(unreal.Rotator(0.0, -46.0, 205.0), False)
                c.set_light_function_material(None)
            elif n == "SkyLight":
                a.light_component.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
                a.light_component.set_intensity(1.1)
            elif n == "ExponentialHeightFog":
                a.component.set_fog_density(0.003)


def runtime():
    w = gworld()
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        for t in a.get_editor_property("tags"):
            if str(t).startswith("CIT_"):
                S["a"][str(t)[4:]] = a
    for short in ("MainGate", "SecondWay"):
        a = S["a"][short]
        tag = "WAR_" + short
        check(len(unreal.GameplayStatics.get_all_actors_with_tag(w, tag)) == 1, "one actor with tag " + tag)
        check(state(short) == 0, "%s starts in state 0" % short)
    kinds = {}
    for key, a in S["a"].items():
        if isinstance(a, unreal.DestructableEnvActor):
            m = comp(a, "StaticMesh")
            ch = unreal.CollisionChannel
            good = m.get_collision_response_to_channel(ch.ECC_PROJECTILE) == unreal.CollisionResponseType.ECR_BLOCK and a.get_component_by_class(unreal.WallHoleDamageComponent)
            kinds.setdefault(bool(good) or key.startswith("Guard_"), []).append(key)   # Guard_*: existing barricades of the game
    check(not kinds.get(False), "%d actors block projectiles and have a hole component; without: %s" % (len(kinds.get(True, [])), kinds.get(False)))


def comp(a, name):
    return next(c for c in a.get_components_by_class(unreal.PrimitiveComponent) if c.get_name() == name)


def comp_any(a, name):
    return next(c for c in a.get_components_by_class(unreal.SceneComponent) if c.get_name() == name)


def state(short):
    return S["a"][short].get_warsaw_state()


def look(a):
    """What is shown and solid; the instant form must equal the played one."""
    out = {}
    for n in ("StaticMesh", "ClosedMesh", "LeafLeft", "LeafRight", "OpenMesh"):
        c = comp(a, n)
        p = c.get_editor_property("relative_location")
        out[n] = (c.is_visible(), str(c.get_collision_enabled()), round(p.x), round(p.y), round(p.z))
    out["mark"] = comp_any(a, "BlastMark").is_visible()
    out["way"] = bool(comp(a, "WayBlock").get_editor_property("can_ever_affect_navigation"))
    return out


def path(nav, a, b):
    w, z = gworld(), S["z"] + 20
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(w, unreal.Vector(a[0], a[1], z), unreal.Vector(b[0], b[1], z), nav)
    pts = list(p.get_editor_property("path_points")) if p else []
    if not pts:
        return None, "none"
    end = math.hypot(pts[-1].x - b[0], pts[-1].y - b[1])
    ln = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1))
    full = not p.is_partial() and end < 150
    return full, "%.0f m%s, ends %.1f m off" % (ln / 100, " PARTIAL" if p.is_partial() else "", end / 100)


def seal(label, want_open):
    """want_open: None = nobody gets in, else the opening that lets all in."""
    navs = unreal.GameplayStatics.get_all_actors_of_class(gworld(), unreal.RecastNavMesh)
    check(len(navs) >= 4, "%s: %d navmeshes" % (label, len(navs)))
    for nav in navs:
        name = nav.get_name().replace("RecastNavMesh-", "")
        res = {}
        for k, o in OUT.items():
            for goal, g in [("vault", VAULT)] + list(ISLAND.items()):
                res[(k, goal)] = path(nav, o, g)
        reach = [k for k, v in res.items() if v[0]]
        inner = path(nav, ISLAND["north court"], VAULT)
        around = path(nav, OUT["north gate"], OUT["south"])
        check(bool(inner[0]) and bool(around[0]), "%s %s: north court to vault inside %s; round the fort %s" % (label, name, inner[1], around[1]))
        if want_open is None:
            check(not reach, "%s %s: sealed, %d of %d outside-inside paths reach (nearest: %s)" % (label, name, len(reach), len(res), res[("old town side", "vault")][1]))
        else:
            check(len(reach) == len(res), "%s %s: open, %d of %d reach; north gate to vault %s; old town side to vault %s" % (
                label, name, len(reach), len(res), res[("north gate", "vault")][1], res[("old town side", "vault")][1]))


def hit(key, start, end, calibre=105.0, mesh="StaticMesh", damage=0.0):
    a = S["a"][key]
    tr, m = a.get_actor_transform(), comp(a, mesh)
    holes = next(h for h in a.get_components_by_class(unreal.WallHoleDamageComponent) if str(h.get_editor_property("WallMeshComponentName")) == mesh)
    s, e = tr.transform_location(unreal.Vector(*start)), tr.transform_location(unreal.Vector(*end))
    d = (e - s).normal()
    simple = m.line_trace_component(s, s + d * 9000, False, False, False)
    if not simple:
        return "missed", 0
    vis = m.line_trace_component(s, s + d * 9000, True, False, False)
    gap = (vis[0] - s).length() - (simple[0] - s).length() if vis else -1
    if damage:
        unreal.GameplayStatics.apply_damage(a, damage, None, None, unreal.DamageType)
    area = holes.debug_fire_test_hit(simple[0], d, calibre)
    return "gap %.0f cm, %.2f m2, holes %d" % (gap, area, holes.get_hole_count()), holes.get_hole_count()


def holes_test():
    front = [((3000, y, 1300), (260, y, z)) for y, z in ((-300, 300), (100, 650), (350, 250), (-100, 450), (250, 950))]
    for key in ("C2_1", "C2_2", "C2_3", "C1_1"):
        res = [hit(key, s, e) for s, e in front] if key != "C1_1" else [hit(key, (3000, 0, 1300), (260, 0, 300))]
        check(max(r[1] for r in res) >= min(3, len(res)), "holes %s: %s" % (key, "; ".join(r[0] for r in res)))
    inner = hit("C2_1", (-3000, 250, 900), (-530, 250, 300))
    check(inner[1] > 0, "hole from the court side: " + inner[0])
    for key, s, e in (("B1_Salient", (3000, 600, 1300), (120, 330, 400)), ("B4_ShoulderL", (3000, 400, 1300), (180, 200, 400)), ("B4_ReentrantR", (3000, 0, 1300), (260, 0, 400)),
                      ("Inner_1", (2000, 200, 900), (110, 200, 300)), ("Barracks", (3000, 300, 900), (440, 300, 330)), ("Battery_1", (2500, 0, 700), (430, 0, 90))):
        r = hit(key, s, e)
        check(r[1] > 0, "hole %s: %s" % (key, r[0]))
    r = hit("MainGate", (3000, 850, 1300), (390, 850, 600))
    check(r[1] > 0, "hole gate pylon: " + r[0])
    r = hit("MainGate", (3000, -300, 1300), (110, -300, 400), 75.0, "LeafLeft")
    check(r[1] > 0, "hole gate leaf: " + r[0])
    r = hit("SecondWay", (3000, 250, 1300), (250, 250, 500), 105.0, "ClosedMesh")
    check(r[1] > 0, "hole bricked-up way: " + r[0])


def alive_test():
    """IsUnitAlive is not reflected. Only a living prop passes a shell on to its holes, so the hit tells; the shut gate is the control."""
    got = {}
    for key in ("MainGate", "START_MainGate"):
        a = S["a"][key]
        h = next(h for h in a.get_components_by_class(unreal.WallHoleDamageComponent) if str(h.get_editor_property("WallMeshComponentName")) == "StaticMesh")
        tr = a.get_actor_transform()
        s, e = (tr.transform_location(unreal.Vector(*v)) for v in ((3000, -850, 1300), (390, -850, 600)))
        r = unreal.SystemLibrary.line_trace_single(gworld(), s, e + (e - s), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        before = h.get_hole_count()
        unreal.GameplayStatics.apply_point_damage(a, 400.0, (e - s).normal(), r, None, None, unreal.DamageType)
        got[key] = h.get_hole_count() - before
    if got["MainGate"] < 1:
        log("NOTE  alive test says nothing: point damage makes no hole on the living gate either")
    else:
        check(got["START_MainGate"] == 0, "a gate that starts open is dead: shell makes %d holes, on the living gate %d" % (got["START_MainGate"], got["MainGate"]))


def drive(key, label, want_cm, half=160.0):
    """The rubble has collision but is not in the navmesh: sweep a medium tank's box through the opening, side by side."""
    a = S["a"][key]
    tr, w = a.get_actor_transform(), gworld()
    others = [x for x in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor) if x != a]
    for bottom in (25, 50, 90):
        free, first = [], {}
        for y in range(-900, 901, 50):
            s, e = tr.transform_location(unreal.Vector(1500, y, bottom + 100)), tr.transform_location(unreal.Vector(-1700, y, bottom + 100))
            r = unreal.SystemLibrary.box_trace_single(w, s, e, unreal.Vector(half, half, 100), a.get_actor_rotation(), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, others, unreal.DrawDebugTrace.NONE, True)
            t = r.to_tuple() if r else None
            if t and t[0]:
                q = tr.inverse_transform_location(t[5])
                first[y] = "%d,%d,%d" % (q.x, q.y, q.z)
            else:
                free.append(y)
        run = best = 0
        for y in range(-900, 901, 50):
            run = run + 1 if y in free else 0
            best = max(best, run)
        width = (best - 1) * 50 + 2 * half if best else 0
        text = "%s: box %d cm above ground has %.1f m clear (free y %s)" % (label, bottom, width / 100, (free[0], free[-1]) if free else None)
        if bottom <= 50:
            check(width >= want_cm, text + ("" if width >= want_cm else " hits " + str(first)))
        else:
            log("     " + text)


def zero_health():
    S["at"] = {}
    for key in ("C2_1", "C2_2", "C2_3", "B1_Salient", "B1_ReentrantL", "SecondWay", "Inner_2"):
        a = S["a"][key]
        for k in range(12):                                            # more holes than the material can show
            hit(key, (3000, -350 + 60 * k, 1300), (260, -350 + 60 * k, 250 + 50 * (k % 7)), 128.0)
        h = a.get_component_by_class(unreal.WallHoleDamageComponent).get_hole_count()
        unreal.GameplayStatics.apply_damage(a, 1.0e7, None, None, unreal.DamageType)
        S["at"][key] = (a.get_actor_location(), h)


def zero_health_after():
    for key, (at, h) in S["at"].items():
        a = S["a"][key]
        ok = unreal.SystemLibrary.is_valid(a)
        m = comp(a, "StaticMesh") if ok else None
        h2 = a.get_component_by_class(unreal.WallHoleDamageComponent).get_hole_count() if ok else -1
        check(ok and m.is_visible() and (a.get_actor_location() - at).length() < 0.1 and m.get_collision_enabled() == unreal.CollisionEnabled.QUERY_AND_PHYSICS and h2 >= min(h, 1),
              "%s at zero health %.0f stands, solid, holes %d -> %d" % (key, a.get_editor_property("Health"), h, h2))
    check(state("SecondWay") == 0, "second way at zero health is still shut")


def shot(name):
    x, y, z, yaw, pitch, dist = VIEWS[name]
    ya, p = math.radians(yaw), math.radians(pitch)
    f = unreal.Vector(math.cos(p) * math.cos(ya), math.cos(p) * math.sin(ya), -math.sin(p))
    c = S["a"]["CAM"]
    c.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_actor_location(unreal.Vector(x, y, S["z"] + z) - f * dist, False, True)
    c.set_actor_rotation(unreal.Rotator(0, -pitch, yaw), True)
    c.camera_component.set_field_of_view(65.0)
    unreal.GameplayStatics.get_player_controller(gworld(), 0).set_view_target_with_blend(c, 0.0)


def settle():
    return "nav"


def script_nogpu():
    runtime()
    g, wy = S["a"]["MainGate"], S["a"]["SecondWay"]
    seal("both shut", None)
    holes_test()
    alive_test()
    drive("START_MainGate", "broken gate", 1000)
    drive("START_SecondWay", "dug way", 500)
    # Harvest's own doors
    g.set_doors_open(True, False)
    yield 1.0
    check(not g.get_is_passable(), "doors on the move: way still blocked")
    yield 5.0
    check(g.get_is_passable() and state("MainGate") == 0, "doors open, state stays 0")
    drive("MainGate", "doors open", 1000)
    yield settle()
    seal("doors open", "gate")
    g.set_doors_open(False, True)
    yield settle()
    seal("doors shut again", None)
    # second way alone
    wy.set_warsaw_state(1, False)
    shut = look(wy)
    check(state("SecondWay") == 1 and shut["ClosedMesh"][0] and not shut["OpenMesh"][0] and not shut["mark"], "second way: the shut look stands until the dust covers it")
    yield 0.8
    check(look(wy)["OpenMesh"][0] and look(wy)["mark"], "second way: 0.8 s later the open look is there")
    check(state("SecondWay") == 1 and not wy.get_is_passable(), "second way collapsing: state 1, not passable yet")
    wy.set_warsaw_state(1, True)
    check(not wy.get_is_passable(), "a repeated call changes nothing")
    yield 3.0
    check(wy.get_is_passable(), "second way dug open")
    check(look(wy) == look(S["a"]["START_SecondWay"]), "played look = start look: %s" % look(wy))
    yield settle()
    seal("second way open", "way")
    wy.set_warsaw_state(0, True)
    yield settle()
    seal("second way sealed again", None)
    wy.set_warsaw_state(1, True)
    check(wy.get_is_passable() and look(wy) == look(S["a"]["START_SecondWay"]), "instant look = start look, passable in the same frame")
    wy.set_warsaw_state(0, True)
    zero_health()
    yield 6.0
    zero_health_after()
    yield settle()
    seal("walls at zero health", None)
    # the gate breaks by normal damage
    n = 0
    while state("MainGate") == 0 and n < 400:
        unreal.GameplayStatics.apply_damage(g, 220.0, None, None, unreal.DamageType)
        n += 1
    check(state("MainGate") == 1, "main gate broke after %d hits of 220" % n)
    check(look(g)["LeafLeft"][0] and not look(g)["OpenMesh"][0] and not g.get_is_passable(), "gate: the leaves stand until the dust covers them")
    yield 2.0
    check(look(g)["mark"] and look(g) == look(S["a"]["START_MainGate"]), "broken look = start look: %s" % look(g))
    check(g.get_is_passable() and g.get_component_by_class(unreal.WallHoleDamageComponent).get_hole_count() > 0, "gate passable, the pylons keep their holes")
    g.set_warsaw_state(1, False)
    g.set_doors_open(False, True)
    check(g.get_is_passable(), "calls on a broken gate change nothing")
    yield settle()
    seal("main gate broken", "gate")
    wy.set_warsaw_state(1, True)
    yield settle()
    seal("both open", "both")
    for key in ("Post_1", "GuardBags_1", "Barracks"):
        unreal.GameplayStatics.apply_damage(S["a"][key], 1.0e7, None, None, unreal.DamageType)
    yield 8.0
    for key, stays in (("Post_1", False), ("GuardBags_1", False), ("Barracks", True)):
        a = S["a"][key]
        try:
            ok = unreal.SystemLibrary.is_valid(a)
        except Exception:  # noqa: BLE001 - Python already lost the object
            ok = False
        check(ok == stays, "%s after its death: %s" % (key, "stands lowered" if ok else "gone"))


def snap(name):
    S["busy"] = True
    unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, "%s%s.png" % (ROOT, name), camera=S["a"]["CAM"])
    S["busy"] = False


def breach(short, view, prefix, times):
    """Before, during (the game stands still for each picture) and after. The game runs at a quarter of its speed, so the moments are exact."""
    w, gs = gworld(), unreal.GameplayStatics
    shot(view)
    yield 4.0
    snap(prefix + "_a_before")
    yield 2.0
    gs.set_global_time_dilation(w, 0.25)
    t0 = gs.get_time_seconds(w)
    S["a"][short].set_warsaw_state(1, False)
    for k, t in enumerate(times):
        while gs.get_time_seconds(w) - t0 < t:
            yield 0.0
        gs.set_game_paused(w, True)
        now = gs.get_time_seconds(w) - t0
        yield 0.8
        log("%s picture at %.2f s, look %s" % (prefix, now, {k2: v[0] for k2, v in look(S["a"][short]).items() if isinstance(v, tuple)}))
        snap("%s_b%d_%03dcs" % (prefix, k, round(now * 100)))
        yield 1.5
        gs.set_game_paused(w, False)
    gs.set_global_time_dilation(w, 1.0)
    yield 14.0
    snap(prefix + "_c_after")
    yield 2.0


def script_gpu():
    runtime()
    w = gworld()
    shot("warmup")
    for path_ in ("4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge", "5Artillery/Stone/NS_Artillery_StoneImpact"):      # compiled before they are needed
        at = pol(342, 7600)
        unreal.NiagaraFunctionLibrary.spawn_system_at_location(w, unreal.load_asset("/Game/RTS_Survival/ImpactSfxVfx/" + path_), unreal.Vector(at[0], at[1], S["z"] + 100))
    yield 25.0
    yield from breach("MainGate", "gate_out", "gate_out", (0.30, 0.42, 0.9, 1.8, 3.5))
    shot("gate_in")
    yield 4.0
    snap("gate_in_c_after")
    yield 2.0
    yield from breach("SecondWay", "way_out", "way_out", (0.30, 0.42, 1.0, 2.0, 3.8))
    shot("way_in")
    yield 4.0
    snap("way_in_c_after")
    yield 2.0


# ------------------------------------------------------------------ Ger_Warschau: opened read-only, never saved
MAP = os.environ.get("CIT_MAP", "")
MAP_VIEWS = [("0", "gate_out"), ("0", "way_out"), ("0", "battery"), ("0", "curtain_in"), ("0", "curtain_54"), ("1", "gate_out"), ("1", "gate_in"), ("1", "way_out"), ("1", "way_in")]


def script_map():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
    yield 20.0
    w, acts = eworld(), unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    check(w.get_path_name().startswith(MAP), "map open: " + w.get_path_name())
    two = {n: [a for a in acts.get_all_level_actors() if a.actor_has_tag("WAR_" + n)] for n in ("MainGate", "SecondWay")}
    check(all(len(v) == 1 for v in two.values()), "openings in the map: %s" % {k: len(v) for k, v in two.items()})
    for cmd in ("ShowFlag.Selection 0", "r.ScreenPercentage 100", "r.TextureStreaming 0", "scalability 3"):
        unreal.SystemLibrary.execute_console_command(w, cmd)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
    ues, last = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem), "0"
    for state_, name in MAP_VIEWS:
        if state_ != last:
            last = state_
            for a in (v[0] for v in two.values()):
                a.set_editor_property("start_state", unreal.WarsawCitadelOpeningState.OPEN)
                check(look(a)["OpenMesh"][0] and look(a)["mark"], a.get_actor_label() + " shown open, in memory only")
        x, y, z, yaw, pitch, dist = VIEWS[name]
        ya, p = math.radians(yaw), math.radians(pitch)
        f = unreal.Vector(math.cos(p) * math.cos(ya), math.cos(p) * math.sin(ya), -math.sin(p))
        cam = unreal.Vector(x + CX, y + CY, BASE + z) - f * dist
        ues.set_level_viewport_camera_info(cam, unreal.Rotator(0, -pitch, yaw))
        yield 20.0 if (state_, name) == MAP_VIEWS[0] else 5.0
        S["busy"] = True
        unreal.AutomationLibrary.finish_loading_before_screenshot()
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, "%smap%s_%s.png" % (ROOT, state_, name))
        S["busy"] = False
        yield 3.0


def tick(delta):
    S["t"] += delta
    if S.get("busy") or S["phase"] == "done":
        return
    ph = S["phase"]
    try:
        if ph == "wait_load" and S["t"] > 15:
            S["phase"] = "placing"
            place()
            if not PICS:
                unreal.SystemLibrary.execute_console_command(eworld(), "RebuildNavigation")
            S["phase"], S["mark"] = "ednav", S["t"]
        elif ph == "ednav" and S["t"] - S["mark"] > 5 and (not building(eworld()) or S["t"] - S["mark"] > 240):
            log("navigation built after %.0f s" % (S["t"] - S["mark"]))
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S["phase"], S["mark"] = "pie", S["t"]
        elif ph == "pie" and gworld() is not None and S["t"] - S["mark"] > 12:
            unreal.GameplayStatics.set_game_paused(gworld(), False)
            for cmd in ("ShowFlag.PostProcessMaterial 0", "r.TextureStreaming 0", "ShowFlag.HUD 0", "scalability 3"):
                unreal.SystemLibrary.execute_console_command(gworld(), cmd)
            S["script"], S["phase"], S["wait"] = (script_gpu() if PICS else script_nogpu()), "script", 0.0
        elif ph == "script":
            if S["wait"] == "nav":
                if S["t"] - S["mark"] < 2.5 or (building(gworld()) and S["t"] - S["mark"] < 60):
                    return
            elif S["t"] - S["mark"] < S["wait"]:
                return
            try:
                S["wait"], S["mark"] = next(S["script"]), S["t"]
            except StopIteration:
                if PICS and MAP and S["phase"] == "script" and not S.get("on_map"):
                    S["on_map"] = True
                    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
                    S["script"], S["wait"], S["mark"] = script_map(), 6.0, S["t"]
                else:
                    finish()
    except Exception as error:  # noqa: BLE001
        import traceback
        S["busy"] = False
        for line in traceback.format_exc().splitlines()[-6:]:
            log(line)
        check(False, "script error in %s: %r" % (ph, error))
        finish()
    if S["t"] > (1350 if PICS else 1000) and S["phase"] != "done":
        check(False, "timeout in " + S["phase"])
        finish()


os.makedirs(ROOT, exist_ok=True)
unreal.register_slate_post_tick_callback(tick)
log("script loaded")
