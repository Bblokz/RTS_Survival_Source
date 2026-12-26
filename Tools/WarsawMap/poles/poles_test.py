"""Throwaway-editor test of the Polish squads on RTS_ToCopySmall (never the shared editor; the map is never saved).
POLES_MODE=fight: headless; every matchup is its own play session, player 1 against player 2 at 12 m, until one side is gone or 75 game seconds.
POLES_MODE=map: headless; both squads at every Defender point of the pockets on a private copy of the newest saved Ger_Warschau, Zawada in the yard.
POLES_MODE=pictures: scalability 3; Poles beside German and Soviet infantry from the camera of the game, their dead, flags and banners from both
sides; then the same squads on the copy of Ger_Warschau.
Launch: run_test.sh <fight|map|pictures> [dev]       result: Saved/Warsaw/poles/<mode>/result.json
"""
import json
import math
import os

import unreal

MODE = os.environ.get("POLES_MODE", "fight")
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/poles/%s/" % MODE
os.makedirs(OUT, exist_ok=True)
SQ = "/Game/RTS_Survival/Blueprints/Squads/"
P = dict(rifles=SQ + "Pol/Squad_Pol_Rifles", support=SQ + "Pol/Squad_Pol_Support", ger_lmg=SQ + "Ger/Barracks_Infantry/LMGSquad/Squad_Ger_LMG",
         ger_jager=SQ + "Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp", rus=SQ + "Rus/Rus_Squad_Mosin")
MATCHES = [("rifles", "rus"), ("support", "rus"), ("ger_lmg", "rus"), ("ger_jager", "rus"), ("rifles", "rus"), ("support", "rus"), ("ger_lmg", "rus"), ("ger_jager", "rus"),
           ("rifles", None), ("support", None), ("ger_jager", None), ("rifles", "rus rus"), ("support", "rus rus"), ("ger_lmg", "rus rus"), ("ger_jager", "rus rus")]                         # None = no enemy: every soldier is killed by hand, the bodies are followed
HOME = (16796, -15808)
FIGHT_SECONDS, SPEED = 75.0, 3.0
PROPS = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Poles/Mesh/SM_WAR_POL_"
S = dict(t=0.0, start_at=int(os.environ.get("POLES_FIRST", "0")), phase="load", mark=0.0, log=[], result={}, busy=False, n=0, placed=[])
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LEVELS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EDITOR = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
GS, KSL = unreal.GameplayStatics, unreal.SystemLibrary


def log(m):
    S["log"].append("%.1f %s" % (S["t"], m)); unreal.log("POLES " + m)


def step(name):
    S["phase"], S["mark"] = name, S["t"]


def finish():
    json.dump(dict(log=S["log"], result=S["result"]), open(OUT + "result.json", "w"), indent=1, default=str)
    step("done"); KSL.quit_editor()


def ground(world, x, y):
    h = KSL.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def place(cls, x, y, yaw, player):
    w = EDITOR.get_editor_world()
    a = unreal.MissionMapTestLibrary.map_test_spawn_actor(w, unreal.EditorAssetLibrary.load_blueprint_class(cls), unreal.Vector(x, y, ground(w, x, y) + 120), unreal.Rotator(0, 0, yaw))      # the editor's own spawn needs a viewport with a size
    for c in a.get_components_by_class(unreal.RTSComponent):
        c.set_editor_property("owning_player", player)
    S["placed"].append(a)
    return a


def soldiers(world):
    out = []
    for a in GS.get_all_actors_of_class(world, unreal.SquadUnit):
        d = a.get_actor_location() - unreal.Vector(HOME[0], HOME[1], a.get_actor_location().z)
        if d.length() < 6000:
            out.append(a)
    return out


def describe(a):
    m = a.get_component_by_class(unreal.SkeletalMeshComponent); sk = m.get_skeletal_mesh_asset() if m else None
    guns = []
    for c in a.get_components_by_class(unreal.ChildActorComponent):
        g = c.get_editor_property("child_actor"); guns.append(g.get_class().get_name() if g else None)
    ph = sk.get_editor_property("physics_asset") if sk else None
    return dict(cls=a.get_class().get_name(), mesh=sk.get_name() if sk else None, guns=guns, physics=ph.get_name() if ph else None,
                anim=m.get_anim_instance().get_class().get_name() if m and m.get_anim_instance() else None, mats=[m.get_material(i).get_name() for i in range(m.get_num_materials())] if m else [])


def side(a):
    return "a" if a.get_class().get_name().startswith(S["names"]) else "b"


def corpses(world):
    n = {}
    for a in GS.get_all_actors_of_class(world, unreal.Actor):
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            sm = c.get_editor_property("static_mesh")
            if sm and "CorpsePose" in sm.get_name() and c.get_instance_count():
                key = "_".join(sm.get_name().split("_")[2:3]); n[key] = n.get(key, 0) + c.get_instance_count()
    return n


def play():
    LEVELS.editor_request_begin_play()


def clear():
    for a in S["placed"]:
        ACTORS.destroy_actor(a)
    S["placed"] = []


KINETIC = unreal.load_class(None, "/Script/RTS_Survival.KineticDamageType")


def pelvis(m, floor):
    return round(m.get_socket_location("pelvis").z - floor, 1)


def kill(world, men=None):
    """Four ways to die, as the harness of the project has them: a shot from the front, a blast beside, fire damage, no sender."""
    S["bodies"] = []
    for i, man in enumerate(men or [m for m in soldiers(world) if side(m) == "a"]):
        mesh = man.get_component_by_class(unreal.SkeletalMeshComponent); at = man.get_actor_location(); how = ("shot", "blast", "plain")[i % 3]
        b = dict(cls=man.get_class().get_name(), how=how, man=man, mesh=mesh, at=[at.x, at.y], floor=at.z - man.get_component_by_class(unreal.CapsuleComponent).get_scaled_capsule_half_height(), track=[]); S["bodies"].append(b)
        if how == "shot":
            GS.apply_point_damage(man, 5000.0, unreal.Vector(-1, 0, 0), unreal.HitResult(), None, None, KINETIC)
        elif how == "blast":
            GS.apply_radial_damage(world, 5000.0, at + unreal.Vector(60, 0, -60), 120.0, KINETIC, [], None, None, True)
        else:
            GS.apply_damage(man, 5000.0, None, None, KINETIC)


def follow(world):
    now = GS.get_time_seconds(world) - S["start"]
    for b in S["bodies"]:
        if "gone" in b:
            continue
        try:
            p = b["mesh"].get_socket_location("pelvis"); v = [round(now, 1), pelvis(b["mesh"], b["floor"]), round(((p.x - b["at"][0]) ** 2 + (p.y - b["at"][1]) ** 2) ** 0.5), int(b["mesh"].is_simulating_physics())]
            if not b["track"] or b["track"][-1][1:] != v[1:]:
                b["track"].append(v)
        except Exception:                      # noqa: BLE001  the soldier was destroyed: a corpse instance took over
            b["gone"] = round(now, 1)


# ---- fight ------------------------------------------------------------------------------------------------------------
def fight(phase, since):
    world = EDITOR.get_game_world()
    if phase == "load" and S["t"] > 15:
        S["n"] = S["start_at"]; step("match")
    elif phase == "match":
        if S["n"] >= int(os.environ.get("POLES_LAST", len(MATCHES))):
            return finish()
        a, b = MATCHES[S["n"]]
        S["names"] = "Pol_" if a in ("rifles", "support") else "Ger_"
        place(P[a], HOME[0] - 600, HOME[1], 0, 1)
        for i, k in enumerate((b or "").split()):
            place(P[k], HOME[0] + 600, HOME[1] + 450 * i, 180, 2)
        play(); step("spawn")
    elif phase == "spawn" and world is not None and since > 8:
        GS.set_game_paused(world, False); KSL.execute_console_command(world, "slomo %g" % SPEED)
        men = soldiers(world); key = "%d_%s_vs_%s" % (S["n"], *MATCHES[S["n"]])
        S["row"] = S["result"][key] = dict(a0=sum(side(m) == "a" for m in men), b0=sum(side(m) == "b" for m in men), men=[describe(m) for m in men if side(m) == "a"] if S["n"] < 2 else [], track=[])
        S["start"] = GS.get_time_seconds(world); log("start %s a=%d b=%d" % (key, S["row"]["a0"], S["row"]["b0"])); step("fight" if MATCHES[S["n"]][1] else "kill")
    elif phase == "kill" and since > 1:
        kill(world); step("fall")
    elif phase == "fall" and since > 0.5:
        S["mark"] = S["t"]; follow(world)
        if GS.get_time_seconds(world) - S["start"] > 16:                          # corpses last 30 seconds
            for b in S["bodies"]:
                b.pop("mesh"); b.pop("man"); log("body " + json.dumps(b))
            S["row"]["bodies"] = S["bodies"]; step("after")
    elif phase == "spawn" and since > 150:
        log("play never started"); finish()
    elif phase == "fight" and since > 1.0:
        S["mark"] = S["t"]; men = soldiers(world); now = GS.get_time_seconds(world) - S["start"]
        a, b = sum(side(m) == "a" for m in men), sum(side(m) == "b" for m in men)
        S["row"]["track"].append([round(now, 1), a, b])
        if a == 0 or b == 0 or now > FIGHT_SECONDS:
            S["row"].update(seconds=round(now, 1), a=a, b=b); step("after")
    elif phase == "after" and since > 4:
        S["row"]["corpses"] = corpses(world); log("end " + json.dumps({k: v for k, v in S["row"].items() if k not in ("men", "track", "bodies")}))
        LEVELS.editor_request_end_play(); step("stop")
    elif phase == "stop" and since > 4 and EDITOR.get_game_world() is None:
        clear(); S["n"] += 1; step("match")


# ---- pictures ---------------------------------------------------------------------------------------------------------
GROUPS = ("rifles", "support", "ger_lmg", "rus")              # side by side, 5 m apart, left to right in the pictures
ONLY_DEAD = bool(os.environ.get("POLES_DEAD"))                 # POLES_DEAD=1: only the bodies, a job of three minutes
GAME = 90                                                     # field of view of the game camera; its arm is 10 to 52 m


def shots():
    x, y = HOME; f = x + 2600
    dead = [("dead_game", (x, y + 3000, 0), 0, 1100, 58, GAME), ("dead_near", (x, y + 2750, 20), 20, 650, 40, 45), ("dead_near2", (x, y + 3250, 20), 20, 650, 40, 45), ("dead_near3", (x, y + 3000, 20), 200, 800, 40, 45)]
    if ONLY_DEAD:
        return dead
    return dead + [("game_usual", (x, y, 0), 0, 1900, 58, GAME), ("game_near", (x, y, 0), 0, 1050, 50, GAME), ("line", (x, y, 40), 0, 2700, 35, 40),
            ("rifles_front", (x, y - 750, 90), 0, 620, 12, 45), ("support_front", (x, y - 250, 90), 0, 620, 12, 45), ("poles_back", (x, y - 500, 60), 180, 900, 25, 45),
            ("leader", (x, y - 1300, 95), 15, 420, 8, 45),
            ("flags_front", (f, y, 330), 0, 1500, 12, 60), ("flags_back", (f, y, 330), 180, 1500, 12, 60)]


def setup_pictures():
    x, y = HOME; w = EDITOR.get_editor_world()
    for i, k in enumerate(GROUPS):
        place(P[k], x, y - 750 + 500 * i, 180, 1)
    for i, k in enumerate(("rifles", "support")):                                    # these two die for the pictures
        place(P[k], x, y + 2750 + 500 * i, 180, 1)
    place(SQ + "Pol/BP_Solo_Pol_Zawada", x, y - 1300, 180, 1)
    z = ground(w, x + 2600, y)
    for i, (k, dz) in enumerate((("FlagWind", 0), ("FlagSmall", 0), ("BannerSign", 520), ("BannerPlain", 520), ("FlagDrape", 300), ("Bunting", 420), ("Armband", 60), ("ArmbandTied", 100), ("ArmbandCrate", 0))):
        a = ACTORS.spawn_actor_from_object(unreal.load_asset(PROPS + k), unreal.Vector(x + 2600 + (500 if k == "Bunting" else 0), y - 1000 + 260 * i, z + dz), unreal.Rotator(0, 0, 180 if k.startswith(("Banner", "FlagD")) else 90 if k == "FlagWind" else 0))
        S["placed"].append(a)
    add_camera(x, y, z)


def add_camera(x, y, z):
    cam = ACTORS.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(x, y, z + 3000)); cam.set_editor_property("tags", ["PolesCam"]); S["placed"].append(cam)
    cam.camera_component.set_editor_property("constrain_aspect_ratio", False); S["cam"] = None


def aim(at, yaw, dist, pitch, fov):
    world = EDITOR.get_game_world()
    cam = S.get("cam") or GS.get_all_actors_with_tag(world, "PolesCam")[0]; S["cam"] = cam
    base = S["floor"] if "floor" in S else ground(world, *HOME)
    r = unreal.Rotator(0, -pitch, yaw); target = unreal.Vector(at[0], at[1], base + at[2]); back = unreal.MathLibrary.get_forward_vector(r) * -dist
    cam.root_component.set_mobility(unreal.ComponentMobility.MOVABLE); cam.set_actor_location(target + back, False, True); cam.set_actor_rotation(r, True)
    cam.camera_component.set_editor_property("field_of_view", fov); GS.get_player_controller(world, 0).set_view_target_with_blend(cam, 0.0)


# ---- the real map -----------------------------------------------------------------------------------------------------
CONTENT, COPY = "D:/UE5Projects/RTS_Survival/Content/", "/Game/RTS_Survival/Blueprints/Squads/Pol/TMP_WarsawPoles_" + MODE
FORCES = "/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/DA_Warschau_Forces"


def real_map():
    """Private copy of the newest saved Ger_Warschau, never saved; run_test.sh deletes it. The real file stays free for its owner."""
    import shutil
    import time
    real, copy = CONTENT + "RTS_Survival/Maps/GerMissions/Ger_Warschau.umap", CONTENT + COPY[6:] + ".umap"
    before = os.stat(real)
    if time.time() - before.st_mtime < 20:
        return False                                                                 # just being saved: again in a moment
    try:
        shutil.copyfile(real, copy); after = os.stat(real)
    except OSError as problem:
        log("map copy: %s" % problem); return False
    if (before.st_size, before.st_mtime) != (after.st_size, after.st_mtime):
        return False
    S["cam"], S["placed"] = None, []
    unreal.EditorLoadingAndSavingUtils.load_map(COPY)
    w = EDITOR.get_editor_world()
    if not w.get_path_name().startswith(COPY):
        raise RuntimeError("wrong map " + w.get_path_name())
    log("map of " + time.strftime("%H:%M", time.localtime(after.st_mtime)))
    order = [c for c in unreal.load_asset(FORCES).get_editor_property("PocketDefenders")]
    S["posts"] = []
    for yard in GS.get_all_actors_of_class(w, unreal.WarsawPocketYard):
        points = yard.get_points("Defender"); at = yard.get_actor_location(); name = yard.get_actor_label()
        log("yard %s at %d %d %d, %d Defender points, %d classes in the forces asset" % (name, at.x, at.y, at.z, len(points), len(order)))
        for i, t in enumerate(points):
            p = t.translation; key = ("rifles", "support")[i % 2]
            S["posts"].append(dict(yard=name, point=i, squad="mission" if i < len(order) else key, at=[p.x, p.y, p.z], centre=[at.x, at.y, at.z]))
            if i < len(order):
                continue                                                              # the mission itself puts its squad here (WarsawPolesPart.cpp)
            a = unreal.MissionMapTestLibrary.map_test_spawn_actor(w, unreal.EditorAssetLibrary.load_blueprint_class(P[key]), p + unreal.Vector(0, 0, 60), t.rotation.rotator())
            for c in a.get_components_by_class(unreal.RTSComponent):
                c.set_editor_property("owning_player", 1)
            S["placed"].append(a)
    if not S["posts"]:
        raise RuntimeError("no pocket yard on the map")
    if MODE == "pictures":
        add_camera(*S["posts"][0]["centre"])
    return True


CONTROL = (9500.0, 30500.0)        # the start square of the player: surely open and navigable


def nav_of(world):
    """Navigation of the infantry. It must be named: without it Python asks a mesh that this project does not have, and every answer is no."""
    return next((a for a in GS.get_all_actors_of_class(world, unreal.RecastNavMesh) if a.get_name().endswith("Character")), None)


def on_nav(world, p, side, up=250.0):
    world = S.get("nav_world") or world
    q = unreal.NavigationSystemV1.project_point_to_navigation(world, p, nav_of(world), None, unreal.Vector(side, side, up))
    return q if q is not None and (q.x, q.y, q.z) != (0.0, 0.0, 0.0) else None


def way(world, a, b):
    world = S.get("nav_world") or world
    w = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, a, b, nav_of(world), None)
    return bool(w and w.is_valid() and not w.is_partial() and len(w.path_points) > 1)


def floor_under(world, x, y, z, own):
    """Height of the first thing below that is no soldier, and its name."""
    h = KSL.line_trace_single(world, unreal.Vector(x, y, z), unreal.Vector(x, y, z - 800), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, own, unreal.DrawDebugTrace.NONE, True)
    t = h.to_tuple() if h else None
    return (t[4].z, "%s.%s" % (t[9].get_name() if t[9] else "?", t[10].get_name() if t[10] else "?")) if t and t[0] else (None, None)


def in_mesh(world, x, y, z, own):
    """What a man with his feet here stands in, by the visible triangles: short rays through his body at three heights, and one down from his head.
    The other checks miss it: houses are of type Destructible and let soldiers pass (only their navigation boxes keep them out)."""
    out = []
    for h in (60, 100, 150):
        for dx, dy in ((30, 0), (0, 30)):
            for a in (1, -1):
                out.append((unreal.Vector(x - a * dx, y - a * dy, z + h), unreal.Vector(x + a * dx, y + a * dy, z + h)))
    out.append((unreal.Vector(x, y, z + 175), unreal.Vector(x, y, z + 40))); found = {}
    for a, b in out:
        h = KSL.line_trace_single(world, a, b, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, own, unreal.DrawDebugTrace.NONE, True); t = h.to_tuple() if h else None
        if t and t[0] and t[9] and "Landscape" not in t[9].get_name():
            n = "%s.%s" % (t[9].get_name(), t[10].get_name() if t[10] else "?"); found[n] = found.get(n, 0) + 1
    return found


def watch(world):
    """Every few seconds: who stands in a visible mesh, and how far he is from where he first stood. Tells a bad point from a man who went into cover."""
    now = GS.get_time_seconds(world) - S["t0"]
    if now < S.get("next_look", 1.0):
        return
    S["next_look"] = now + 3.0; everyone = list(GS.get_all_actors_of_class(world, unreal.SquadUnit)); men = [m for m in everyone if m.get_class().get_name().startswith("Pol_")]
    own = everyone + [c for m in men for c in m.get_attached_actors()]; first = S.setdefault("first_at", {}); bad = []
    for m in men:
        at = m.get_actor_location(); z = at.z - m.get_component_by_class(unreal.CapsuleComponent).get_scaled_capsule_half_height(); first.setdefault(m.get_name(), (at.x, at.y))
        hit = in_mesh(world, at.x, at.y, z, own)
        if hit:
            f = first[m.get_name()]; bad.append("%s %s %d cm from his first place" % (m.get_name()[8:], hit, ((f[0] - at.x) ** 2 + (f[1] - at.y) ** 2) ** 0.5))
    log("look at %.0f s: %d men, in a mesh %d: %s" % (now, len(men), len(bad), "; ".join(bad)))


def nav_ready(world):
    p = unreal.Vector(CONTROL[0], CONTROL[1], floor_under(world, CONTROL[0], CONTROL[1], 3000, [])[0] or 0)
    q = on_nav(world, p, 100.0, 2500.0)
    return q is not None and not unreal.NavigationSystemV1.is_navigation_being_built(world), q


def map_check(world):
    """Every soldier belongs to the nearest post: is he there, on the ground, on the navigation, out of walls, and can he walk to his yard's centre?
    The mission puts its own squads on the first Defender points (PocketDefenders); the test fills the others."""
    everyone = list(GS.get_all_actors_of_class(world, unreal.SquadUnit)); men = [m for m in everyone if m.get_class().get_name().startswith("Pol_")]
    own = everyone + [c for m in men for c in m.get_attached_actors()]               # a gun in his hands is no ground
    rows = [dict({k: v for k, v in p.items() if k != "new"}, men=0, far=0.0, foot=[], off_nav=0, no_way=0, inside=[], mesh=[], on=[]) for p in S["posts"]]
    if nav_ready(world)[1] is None:
        S["nav_world"] = EDITOR.get_editor_world(); log("the game has no navigation at the start square: the editor world's is used")
    q = nav_ready(world)[1]; log("control: start square on the navigation %s, way 20 m further %s" % (q, way(world, q, q + unreal.Vector(0, 2000, 0)) if q else None))
    for row in rows:
        c = unreal.Vector(*row["centre"]); row["goal"] = on_nav(world, c, 600.0, 400.0)
    for m in men:
        at = m.get_actor_location(); cap = m.get_component_by_class(unreal.CapsuleComponent); foot = at - unreal.Vector(0, 0, cap.get_scaled_capsule_half_height())
        row = min(rows, key=lambda q: (q["at"][0] - at.x) ** 2 + (q["at"][1] - at.y) ** 2)
        d = ((row["at"][0] - at.x) ** 2 + (row["at"][1] - at.y) ** 2) ** 0.5
        z, what = floor_under(world, at.x, at.y, at.z, own)
        row["men"] += 1; row["far"] = round(max(row["far"], d)); row["foot"].append(None if z is None else round(foot.z - z))
        if what and "Landscape" not in what and what not in row["on"]:
            row["on"].append(what)
        if z is None or not -15 < foot.z - z < 25:
            log("odd height: %s at %d %d %d, foot %d, ground %s %s" % (m.get_name(), at.x, at.y, at.z, foot.z, z, what))
        n = on_nav(world, foot, 60.0)
        if n is None:
            row["off_nav"] += 1; f = on_nav(world, foot, 1500.0, 400.0)
            log("off the navigation: %s at %d %d %d, nearest place %s" % (m.get_name(), foot.x, foot.y, foot.z, None if f is None else "%d %d %d, %d cm" % (f.x, f.y, f.z, ((f.x - foot.x) ** 2 + (f.y - foot.y) ** 2) ** 0.5)))
        got = KSL.capsule_overlap_components(world, at + unreal.Vector(0, 0, 10), cap.get_scaled_capsule_radius() * 0.6, cap.get_scaled_capsule_half_height() * 0.75, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1], None, own)
        for c in (got or []):                                          # solid things he stands in
            mesh = c.get_editor_property("static_mesh") if isinstance(c, unreal.StaticMeshComponent) else None
            what = "%s.%s (%s)" % (c.get_owner().get_actor_label(), c.get_name(), mesh.get_name() if mesh else c.get_class().get_name())
            if "Landscape" not in what:
                row["inside"].append("%s: %s at %d %d %d" % (m.get_name(), what, at.x, at.y, at.z))
        for what, rays in in_mesh(world, foot.x, foot.y, foot.z, own).items():
            row["mesh"].append("%s: %s, %d of 13 rays, at %d %d %d" % (m.get_name(), what, rays, foot.x, foot.y, foot.z))
        row["no_way"] += not (n is not None and row["goal"] is not None and way(world, n, row["goal"]))
    for q in rows:
        n = on_nav(world, unreal.Vector(*q["at"]), 1500.0, 400.0)
        q["nav_cm"] = None if n is None else round(((n.x - q["at"][0]) ** 2 + (n.y - q["at"][1]) ** 2) ** 0.5)      # from the point itself to the nearest navigable place
        q["goal"] = q["goal"] is not None
        q["at"] = [round(v) for v in q["at"]]; q["centre"] = [round(v) for v in q["centre"]]; log("post " + json.dumps(q))
    S["result"]["map_posts"], S["result"]["map_men"] = rows, len(men)
    log("map men %d of %d expected, off the navigation %d, without a way %d, inside something %d" % (len(men), 5 * len(rows), sum(q["off_nav"] for q in rows), sum(q["no_way"] for q in rows), sum(len(q["inside"]) for q in rows)))
    for who in ("mission", "test"):
        part = [q for q in rows if (q["squad"] == "mission") == (who == "mission")]
        log("%s squads: %d men, off the navigation %d, without a way %d, in visible meshes %s" % (who, sum(q["men"] for q in part), sum(q["off_nav"] for q in part), sum(q["no_way"] for q in part), [x for q in part for x in q["mesh"]]))


def free_circle(world, c, goal, radius=300):
    """Is there room for a squad: every place up to radius on the navigation at the same height, and a short way to the goal?"""
    if on_nav(world, c, 25.0, 60.0) is None:
        return False
    for reach in (radius, radius * 0.7, radius * 0.4):
        for k in range(16):
            t = k * math.pi / 8; q = unreal.Vector(c.x + reach * math.cos(t), c.y + reach * math.sin(t), c.z); n = on_nav(world, q, 25.0, 60.0)
            if n is None or abs(n.x - q.x) + abs(n.y - q.y) > 25 or in_mesh(world, n.x, n.y, n.z, []):
                return False
    w = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, c, goal, nav_of(world), None)
    return w.is_valid() and not w.is_partial() and w.get_path_length() < 1.6 * ((goal.x - c.x) ** 2 + (goal.y - c.y) ** 2) ** 0.5 + 600


def better_points(world):
    """The nearest place to each Defender point where all five men stand free."""
    taken = []
    for p in S["posts"]:
        old = unreal.Vector(*p["at"]); goal = on_nav(world, unreal.Vector(*p["centre"]), 600.0, 400.0); p["new"] = None
        for reach in range(0, 1600, 50):
            for k in range(1 if reach == 0 else 24):
                c = on_nav(world, unreal.Vector(old.x + reach * math.cos(k * math.pi / 12), old.y + reach * math.sin(k * math.pi / 12), old.z), 25.0, 150.0)
                if p["new"] is None and c is not None and goal is not None and all((c.x - x) ** 2 + (c.y - y) ** 2 > 450 ** 2 for x, y in taken) and free_circle(world, c, goal):
                    p["new"] = [c.x, c.y, c.z]; taken.append((c.x, c.y))
            if p["new"]:
                break
        log("free place %s %d: %s -> %s, moved %s cm" % (p["yard"], p["point"], [round(v) for v in p["at"]], p["new"] and [round(v) for v in p["new"]], p["new"] and round(((p["new"][0] - old.x) ** 2 + (p["new"][1] - old.y) ** 2) ** 0.5)))


def send(world):
    """Orders every Polish squad to its yard's centre, to see who cannot leave his place."""
    S["was"] = [(m, m.get_actor_location()) for m in GS.get_all_actors_of_class(world, unreal.SquadUnit) if m.get_class().get_name().startswith("Pol_")]; n = 0
    for c in GS.get_all_actors_of_class(world, unreal.SquadController):
        if not c.get_class().get_name().startswith("Squad_Pol"):
            continue
        at = c.get_actor_location(); p = min(S["posts"], key=lambda q: (q["at"][0] - at.x) ** 2 + (q["at"][1] - at.y) ** 2)
        n += bool(unreal.MissionMapTestLibrary.map_test_order_planned_squad_move(c, on_nav(world, unreal.Vector(*p["centre"]), 600.0, 400.0)))
    log("ordered %d squads to the middle of their yards" % n)


def sent(world):
    stuck = 0
    for m, a in S["was"]:
        if not KSL.is_valid(m):
            continue
        b = m.get_actor_location(); d = ((a.x - b.x) ** 2 + (a.y - b.y) ** 2) ** 0.5
        if d < 300:
            stuck += 1; log("did not walk: %s at %d %d %d, moved %d cm" % (m.get_name(), a.x, a.y, a.z, d))
    log("walk: %d men ordered, %d moved less than 3 m" % (len(S["was"]), stuck)); S["result"]["walk_%d" % S.get("pass", 1)] = [len(S["was"]), stuck]


def second_pass():
    """All 18 squads on the better points; the mission's own list is emptied in memory only (nothing is saved)."""
    unreal.load_asset(FORCES).set_editor_property("PocketDefenders", []); w = EDITOR.get_editor_world(); clear(); S["pass"] = 2; S["result"]["first"] = S["result"].get("map_posts"); S.pop("nav_world", None); S["landed"] = False
    for i, p in enumerate(S["posts"]):
        p["at"] = p["new"] or p["at"]; p["squad"] = ("rifles", "support")[i % 2]; turn = math.degrees(math.atan2(p["centre"][1] - p["at"][1], p["centre"][0] - p["at"][0]))
        a = unreal.MissionMapTestLibrary.map_test_spawn_actor(w, unreal.EditorAssetLibrary.load_blueprint_class(P[p["squad"]]), unreal.Vector(p["at"][0], p["at"][1], p["at"][2] + 60), unreal.Rotator(0, 0, turn + 180))
        for c in a.get_components_by_class(unreal.RTSComponent):
            c.set_editor_property("owning_player", 1)
        S["placed"].append(a)
    log("second pass: all squads on the free places")


def map_shots(world):
    out, seen = [], {}
    for p in S["posts"]:
        seen.setdefault(p["yard"], []).append(p)
    for yard, posts in seen.items():
        c, q = posts[0]["centre"], posts[0]["at"]; n = yard.replace("WAR_POC_Yard_", "")
        out += [("map_%s_game" % n, (c[0], c[1], 0), -90, 3000, 58, GAME, c[2]), ("map_%s_post" % n, (q[0], q[1], 50), -90, 1100, 50, GAME, q[2])]
    return out


def show(world, shot):
    if len(shot) > 6:
        S["floor"] = shot[6]
    aim(*shot[1:6])


def pictures(phase, since):
    world = EDITOR.get_game_world()
    if phase == "load" and S["t"] > 20:
        step("small" if ONLY_DEAD else "map")                                          # the yards of the real map first, then the small map
    elif phase == "map" and since > 3:
        S["mark"] = S["t"]
        if real_map():
            S["on_map"] = True; step("ednav")
    elif phase == "ednav" and since > 2:                                               # opening the copy rebuilds the navigation; a game started before that gets an empty one
        w = EDITOR.get_editor_world(); busy = unreal.NavigationSystemV1.is_navigation_being_built(w)
        if MODE != "map" or (since > 10 and (not busy or since > 420)):
            log("editor navigation after %.0f s: still building %s, start square %s" % (since, busy, nav_ready(w)[1])); MODE == "map" and better_points(w); play(); step("spawn")
    elif phase == "spawn" and since > 400:
        log("play never started"); finish()
    elif phase == "spawn" and world is not None and since > (12 if S.get("landed") and MODE == "map" else 25 if S.get("on_map") else 14):
        GS.set_game_paused(world, False)
        if S.get("on_map") and not S.get("landed"):                                    # the match starts paused: give them time to reach the ground
            S["landed"] = True; S["t0"] = GS.get_time_seconds(world); S["next_look"], S["first_at"] = 1.0, {}; S["mark"] = S["t"] - 13; return
        if MODE == "map":
            watch(world)
        if MODE == "map" and (since < 45 or (not nav_ready(world)[0] and since < 60)):
            return                                                                     # navigation still being built
        if S.get("on_map"):
            log("game seconds since the start %.1f" % (GS.get_time_seconds(world) - S["t0"]))
            if MODE == "map":
                map_check(world); send(world); return step("walk")
        for c in ("scalability 3", "ShowFlag.PostProcessMaterial 0", "r.Streaming.FullyLoadUsedTextures 1", "ShowFlag.Fog 1"):
            KSL.execute_console_command(world, c)
        if not S.get("on_map"):
            S["result"]["men"] = [describe(m) for m in soldiers(world)]
        S["queue"] = map_shots(world) if S.get("on_map") else shots(); show(world, S["queue"][0]); step("warm")
    elif phase == "walk" and since > 30:
        sent(world); LEVELS.editor_request_end_play(); step("again")
    elif phase == "again" and since > 5 and world is None:
        if S.get("pass") == 2 or os.environ.get("POLES_ONEPASS"):                    # one pass: only the points as the map has them
            return finish()
        second_pass(); play(); step("spawn")
    elif phase == "warm" and since > (8 if S.get("on_map") else 14):
        if not S.get("on_map"):
            S["start"] = GS.get_time_seconds(world); doomed = [m for m in soldiers(world) if m.get_actor_location().y > HOME[1] + 2000]
            log("dead for the pictures: %d" % len(doomed)); kill(world, doomed)
        step("fallen")
    elif phase == "fallen" and since > (0 if S.get("on_map") else 7):
        step("next")
    elif phase == "next" and since > 0.5:
        if not S["queue"]:
            LEVELS.editor_request_end_play()
            if not S.get("on_map"):
                log("pictures done"); return finish()
            return step("leave")
        S["shot"] = S["queue"].pop(0); show(world, S["shot"]); step("settle")
    elif phase == "leave" and since > 5 and world is None:
        S["placed"] = []; S["on_map"] = False; S.pop("floor", None)
        unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall"); step("small")
    elif phase == "small" and since > 3:
        setup_pictures(); play(); step("spawn")
    elif phase == "settle" and since > (6 if S.get("on_map") else 1.5 if S["shot"][0].startswith("dead") else 4):
        S["busy"] = True
        try:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + S["shot"][0] + ".png", camera=S["cam"])
        finally:
            S["busy"] = False
        log("picture %s, corpses %s" % (S["shot"][0], corpses(world)) if S["shot"][0].startswith("dead") else "picture " + S["shot"][0]); step("wait")
    elif phase == "wait" and since > 2:
        step("next")


def tick(dt):
    S["t"] += dt
    if S["busy"] or S["phase"] == "done":
        return
    try:
        (fight if MODE == "fight" else pictures)(S["phase"], S["t"] - S["mark"])
        if S["t"] > (390 if MODE == "pictures" else 1100):
            log("timeout in " + S["phase"]); finish()
    except Exception as e:                    # noqa: BLE001
        import traceback
        log("ERROR in %s: %r %s" % (S["phase"], e, traceback.format_exc()[-500:])); finish()


READY = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/poles/ready_for_pictures"        # written when textures and corpse poses are saved
if MODE == "pictures" and not os.path.exists(READY):
    log("assets not ready: the graphics card goes back"); S["phase"] = "done"; json.dump(dict(log=S["log"], result={}), open(OUT + "result.json", "w")); KSL.quit_editor()
else:
    unreal.register_slate_post_tick_callback(tick)
