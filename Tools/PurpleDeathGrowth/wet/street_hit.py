"""Inside a game started with -PurpleDeathScript, to see street pieces before and after shell holes in the light of the map:
street_hit.py find                 lists the pieces that can take holes and picks one sunlit one of each kind, the kinds of WANT first
street_hit.py view <n> <yaw> <distance>   camera on the n-th pick        street_hit.py hit <n> <yaw>   two holes (75 and 37 mm) where that camera looks"""
import sys
import unreal as E
WANT = ("Kiosk", "AdColumn", "CarVan", "TramStop", "MetroEntrance", "CarSmall", "Fountain")
SL, ML = E.SystemLibrary, E.MathLibrary
camera = next(c for c in E.ObjectIterator(E.CameraActor) if c.get_world() and c.get_class().get_name() == "CameraActor" and c.get_name().startswith("CameraActor"))
w = camera.get_world()


def trace(a, b, ignore=()):
    r = SL.line_trace_single(w, a, b, E.TraceTypeQuery.TRACE_TYPE_QUERY1, True, list(ignore), E.DrawDebugTrace.NONE, True)
    return r.to_tuple() if r else None


def turn(yaw):
    return E.Rotator(roll=0, pitch=-38, yaw=yaw)


if sys.argv[1] == "find":
    sun = next(a for a in E.GameplayStatics.get_all_actors_of_class(w, E.DirectionalLight))
    E.log("PD_STREET sun %s %.2f" % (sun.get_actor_rotation(), sun.light_component.intensity))
    way, best, n = sun.get_actor_forward_vector(), {}, 0
    for a in E.GameplayStatics.get_all_actors_of_class(w, E.Actor):
        if "/Paris/Streets/" not in a.get_class().get_path_name() or not a.get_components_by_class(E.WallHoleDamageComponent):
            continue
        n += 1
        b, e = a.get_actor_bounds(True)
        up = b + E.Vector(0, 0, e.z * .3)
        if e.length() > 80 and trace(up - way * 30000, up, [a]) is None:
            best.setdefault(a.get_class().get_name(), a)
    names = sorted(best, key=lambda k: next((i for i, s in enumerate(WANT) if s in k), 99))
    E.pd_street = [best[k] for k in names]
    E.log("PD_STREET %d pieces with holes, %d kinds in the sun: %s" % (n, len(names), names))
else:
    i, yaw = int(sys.argv[2]), float(sys.argv[3])
    if i < len(E.pd_street):
        a = E.pd_street[i]
        b, e = a.get_actor_bounds(True)
        if sys.argv[1] == "view":
            r = turn(yaw)
            far = max(float(sys.argv[4]), e.length() * 2.6)
            camera.set_actor_location_and_rotation(b - ML.get_forward_vector(r) * far, r, False, True)
            E.log("PD_STREET view %d %s at %s far %.0f" % (i, a.get_class().get_name(), b, far))
        else:
            c = a.get_components_by_class(E.WallHoleDamageComponent)[0]
            d = ML.get_forward_vector(E.Rotator(roll=0, pitch=-8, yaw=yaw))
            side = E.Vector(-d.y, d.x, 0)
            for s, z, mm in ((-.15, .25, 75), (.2, -.1, 37)):
                p = b + side * (e.length() * s * .6) + E.Vector(0, 0, e.z * z)
                h = trace(p - d * 1500, p + d * 300)
                at = p if h is None or h[9] != a else h[5]
                E.log("PD_STREET hit %d %s %.0f mm: removed %.2f m2 at %s, trace met %s" % (i, a.get_class().get_name(), mm, c.debug_fire_test_hit(at, d, mm), at, h and h[9] and h[9].get_name()))
            for m in a.get_components_by_class(E.StaticMeshComponent):
                E.log("PD_STREET wears %s" % [str(x and x.get_base_material().get_name()) for x in m.get_materials()])
