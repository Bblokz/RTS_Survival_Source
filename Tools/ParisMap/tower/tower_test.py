"""Paris Tower test bench inside a throwaway editor on RTS_ToCopySmall (never saved): two quays 70 m apart, a bed 4.8 m
deep, stump, wreck and props at map positions, 200 m above the template's own ground.
    import tower_test as t; t.setup(); t.nav_start() ...; t.nav(); t.shots("round1")
"""
import json
import math

import unreal

HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Tower/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/tower/"
Z0 = 20000.0
TAG = "PT_TEST"
MT = unreal.MissionMapTestLibrary
SPINE = [(-4300, -5000), (600, -4400), (4700, -3900), (10200, -3200)]
LINE = [(-1600, -14000), (600, -5000), (1200, 6000)]
V = unreal.Vector


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()


def spawn(cls, x, y, z, yaw=0.0):
    a = MT.map_test_spawn_actor(world(), cls, V(x, y, z + Z0), unreal.Rotator(0, 0, yaw))
    a.tags = [TAG]
    return a


def box(cx, cy, cz, sx, sy, sz, yaw, mat):
    a = spawn(unreal.StaticMeshActor, cx, cy, cz, yaw)
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
    a.set_actor_scale3d(V(sx / 100, sy / 100, sz / 100))
    c.set_collision_profile_name("GroundNoBuilding")
    m = unreal.load_asset(mat)
    if m:
        c.set_material(0, m)
    c.set_mobility(unreal.ComponentMobility.STATIC)
    c.set_editor_property("can_ever_affect_navigation", True)
    return a


def bp(name, x, y, z, yaw=0.0):
    return spawn(unreal.EditorAssetLibrary.load_blueprint_class(HOME + name), x, y, z, yaw)


def setup():
    ground = "/Game/RTS_Survival/Blueprints/Environment/OreMountains/A4Viaduct/MI_A4_Concrete"
    dark = "/Game/RTS_Survival/Blueprints/Environment/Paris/Tower/Materials/MI_ParisTower_Soot"
    for a in actors():
        if TAG in [str(t) for t in a.tags]:
            a.destroy_actor()
    for (ax, ay), (bx, by) in zip(LINE, LINE[1:]):
        yaw = math.degrees(math.atan2(by - ay, bx - ax))
        ln = math.hypot(bx - ax, by - ay)
        nx, ny = -math.sin(math.radians(yaw)), math.cos(math.radians(yaw))        # west-to-east line: normal points south
        for side, depth in ((1, 16000), (-1, 12000)):
            cx, cy = (ax + bx) / 2 + nx * side * (3500 + depth / 2), (ay + by) / 2 + ny * side * (3500 + depth / 2)
            box(cx, cy, -400, ln + 200, depth, 800, yaw, ground)
    box(600, -4500, -530, 14000, 24000, 100, 0, dark)
    for row in json.load(open(OUT + "placement.json"))["actors"]:
        x, y, z = row["at"]
        a = spawn(unreal.load_class(None, row["class"]), x, y, z, row["yaw"])
        a.set_actor_label("TEST_" + row["label"])
    for a in actors():
        if a.get_class().get_name() == "NavMeshBoundsVolume":
            ext = a.get_actor_bounds(False)[1]
            s = a.get_actor_scale3d()
            a.set_actor_scale3d(V(s.x * 13000 / ext.x, s.y * 9000 / ext.y, s.z * 1200 / ext.z))
            a.set_actor_location(V(-1500, -4500, Z0), False, False)
            print("nav bounds", a.get_actor_bounds(False))
            break
    print("setup ok", len([1 for a in actors() if TAG in [str(t) for t in a.tags]]))


def at(s, t=0.0):
    pts, seg = SPINE, [0.0]
    for a, b in zip(pts, pts[1:]):
        seg.append(seg[-1] + math.dist(a, b))
    i = max(k for k in range(3) if seg[k] <= max(s, 0.0))
    f = ((pts[i + 1][0] - pts[i][0]) / (seg[i + 1] - seg[i]), (pts[i + 1][1] - pts[i][1]) / (seg[i + 1] - seg[i]))
    return pts[i][0] + f[0] * (s - seg[i]) - f[1] * t, pts[i][1] + f[1] * (s - seg[i]) + f[0] * t


def lateral(x, y):
    best = 1e9
    for a, b in zip(SPINE, SPINE[1:]):
        dx, dy = b[0] - a[0], b[1] - a[1]
        u = max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy)))
        best = min(best, math.hypot(x - a[0] - dx * u, y - a[1] - dy * u))
    return best


def ground_z(x, y, top=900.0):
    """What units stand on: the project's Landscape trace channel."""
    r = unreal.SystemLibrary.line_trace_single(world(), V(x, y, Z0 + top), V(x, y, Z0 - 900), unreal.TraceTypeQuery.ECC_LANDSCAPE,
                                               False, [], unreal.DrawDebugTrace.NONE, True)
    if r is None:
        return None
    t = r.to_tuple()
    return t[4].z - Z0 if t[0] else None


def path(nav, a, b, za=60.0, zb=60.0):
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world(), V(a[0], a[1], Z0 + za), V(b[0], b[1], Z0 + zb), nav)
    pts = list(p.get_editor_property("path_points")) if p else []
    ln = sum(math.dist((q.x, q.y, q.z), (r.x, r.y, r.z)) for q, r in zip(pts, pts[1:])) / 100.0
    ok = bool(pts) and not p.is_partial() and math.hypot(pts[-1].x - b[0], pts[-1].y - b[1]) < 300
    return ok, ln, pts


def nav():
    out, fails = {}, 0
    navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in actors() if isinstance(a, unreal.RecastNavMesh)}
    print("nav datas", sorted(navs))
    heart, foot, north, tip = (-8300, -5000), at(-150), at(10250), (11050, -3090)
    tests = [("heart to north quay", heart, north), ("north quay to heart", north, heart),
             ("lane west 4.5 m", at(200, -450), at(9500, -450)), ("lane east 4.5 m", at(9500, 450), at(200, 450)),
             ("foot to beyond the tip", foot, tip), ("heart out south", heart, (-13500, -5000)), ("heart out east", heart, (-8300, 1200)),
             ("heart out west", heart, (-8300, -10800)), ("heart out north-east", heart, (-4300, 1500))]
    for name, nav_ in sorted(navs.items()):
        for label, a, b in tests:
            ok, ln, pts = path(nav_, a, b)
            on = [lateral(p.x, p.y) for p in pts if -3500 < p.x < 5000]
            straight = math.dist(a, b) / 100.0
            good = ok and ln < straight * 1.25 + 6
            fails += not good
            out["%s | %s" % (name, label)] = dict(ok=good, metres=round(ln, 1), straight=round(straight, 1), off_spine_cm=round(max(on or [0])))
            print("PASS" if good else "FAIL", name, label, out["%s | %s" % (name, label)])
        if name.startswith("Character"):
            ok, ln, pts = path(nav_, (900, -1800), (200, -7000), -430, -430)
            good = ok and ln < 60 and max(p.z for p in pts) - Z0 < -350
            fails += not good
            print("PASS" if good else "FAIL", "infantry strip under the broken back", ok, round(ln, 1), [round(p.z - Z0) for p in pts][:6])
    worst, slope, holes = 0.0, 0.0, 0
    prof = []
    for t in range(-690, 700, 138):
        last = None
        for s in range(-400, 10200, 25):
            z = ground_z(*at(s, t))
            if z is None or z < -300:
                holes += 1
                continue
            if t == 0 and s % 500 == 0:
                prof.append((s, round(z, 1)))
            if last is not None:
                worst = max(worst, abs(z - last))
                slope = max(slope, abs(z - last) / 25.0)
            last = z
    good = holes == 0 and worst < 12
    fails += not good
    print("PASS" if good else "FAIL", "deck surface: holes %d, worst step per 25 cm %.1f cm, steepest %.1f deg" % (holes, worst, math.degrees(math.atan(slope))))
    print("centre line", prof)
    clear = 400
    for s in range(100, 9700, 200):                      # nothing solid inside the lane from 30 cm to 5 m
        for t in (-680, -340, 0, 340, 680):
            x, y = at(s, t)
            z = ground_z(x, y) or 0
            r = unreal.SystemLibrary.line_trace_single(world(), V(x, y, Z0 + 500), V(x, y, Z0 + z + 30), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                       False, [], unreal.DrawDebugTrace.NONE, True)
            if r is not None and r.to_tuple()[0]:
                clear = 0
                print("lane blocked at", s, t)
    print("PASS" if clear else "FAIL", "lane volume free"), print("FAILS", fails)
    json.dump(out, open(OUT + "nav_report.json", "w"), indent=1)


def wait_nav():
    import time
    st = dict(t0=time.time(), ok=None)
    unreal.SystemLibrary.execute_console_command(world(), "RebuildNavigation")

    def tick():
        now = time.time()
        if unreal.NavigationSystemV1.is_navigation_being_built(world()):
            st["ok"] = None
        elif st["ok"] is None:
            st["ok"] = now
        if st["ok"] and now - st["ok"] > 12 and now - st["t0"] > 20:
            print("nav built in %.0f s" % (now - st["t0"]))
            return True
        if now - st["t0"] > 900:
            raise RuntimeError("nav never finished")
        return False
    return tick


# ------------------------------------------------------------------ pictures
def rts(x, y, yaw, dist, pitch, fov=60.0):
    a, p = math.radians(yaw), math.radians(pitch)
    return (x - math.cos(a) * math.cos(p) * dist, y - math.sin(a) * math.cos(p) * dist, math.sin(p) * dist), (x, y, 0), fov


VIEWS = {
    "rts_heart": rts(-8300, -5000, -20, 9000, 55), "rts_heart_close": rts(-8000, -5000, -20, 5000, 52),
    "rts_foot": rts(-3300, -4900, -20, 7000, 55), "rts_mid": rts(1500, -4300, -20, 9000, 55), "rts_mid_close": rts(600, -4400, 60, 4000, 48),
    "rts_north": rts(6500, -3700, -20, 8000, 55), "rts_wide": rts(-500, -4500, -20, 19000, 50),
    "hero_0": ((10148, -2769, 3045), (7600, -3500, 300), 90), "hero_1": ((8650, -3460, 6190), (2000, -4200, 300), 90),
    "hero_2": ((7152, -4148, 9344), (-3600, -4900, 300), 90), "victory_1": ((-6590, -4377, 7301), (-8300, -5000, 0), 90),
    "break_2": ((-7721, -5334, 2330), (-8300, -5000, 0), 90), "eye_south": ((-17500, -6300, 900), (-8300, -5000, 1500), 70),
    "eye_quay": ((-1200, 2600, 500), (700, -4500, 100), 70), "eye_head": ((11200, -5200, 700), (8800, -3400, 250), 60),
}


def light():
    if any(a.get_actor_label().startswith("PTL_") for a in actors()):
        return
    for a in actors():
        if a.get_class().get_name() in ("DirectionalLight", "SkyLight", "ExponentialHeightFog", "PostProcessVolume", "SkyAtmosphere"):
            a.set_is_temporarily_hidden_in_editor(True)
            for c in a.get_components_by_class(unreal.SceneComponent):
                c.set_visibility(False)
    sun = spawn(unreal.DirectionalLight, 0, 0, 5000)
    sun.set_actor_label("PTL_sun")
    sun.set_actor_rotation(unreal.Rotator(0, -44, 140), False)
    c = sun.get_component_by_class(unreal.DirectionalLightComponent)
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_intensity(6.0)
    c.set_light_color(unreal.LinearColor(1.0, 0.92, 0.8))
    sky = spawn(unreal.SkyLight, 0, 0, 5000)
    sky.set_actor_label("PTL_sky")
    k = sky.get_component_by_class(unreal.SkyLightComponent)
    k.set_mobility(unreal.ComponentMobility.MOVABLE)
    k.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    k.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
    k.set_intensity(3.0)
    k.recapture_sky()


def shots(folder, only=None, w=1600, h=900):
    light()
    out = OUT + folder
    rt = unreal.RenderingLibrary.create_render_target2d(world(), w, h, unreal.TextureRenderTargetFormat.RTF_RGBA16F)
    cap = spawn(unreal.SceneCapture2D, 0, 0, 0)
    c = cap.capture_component2d
    c.texture_target = rt
    c.capture_every_frame = False
    c.capture_on_movement = False
    c.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_HDR)
    for name, (eye, look, fov) in VIEWS.items():
        if only and name not in only:
            continue
        e, l_ = V(eye[0], eye[1], eye[2] + Z0), V(look[0], look[1], look[2] + Z0)
        cap.set_actor_location_and_rotation(e, unreal.MathLibrary.find_look_at_rotation(e, l_), False, False)
        c.set_editor_property("fov_angle", fov)
        for _ in range(3):
            c.capture_scene()
        unreal.RenderingLibrary.export_render_target(world(), rt, out, name + ".exr")
    cap.destroy_actor()
    print("shots", folder)
