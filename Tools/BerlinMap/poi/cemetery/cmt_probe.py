"""Read-only probe of the old gasometer site on Ger_Berlin (cemetery POI). Writes Saved/BerlinPOI/cemetery/probe.json."""
import json
import math
import os

import unreal

C = (4300.0, 35000.0)
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/cemetery/"
GLAND = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/gasometer/land/"


def eas():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def run(radius=14000.0):
    os.makedirs(OUT, exist_ok=True)
    rep = {}
    land = [a for a in eas().get_all_level_actors() if isinstance(a, unreal.LandscapeProxy)][0]
    tl = land.get_editor_property("target_layers")
    keys = list(tl.keys())
    infos = [tl[k].get_editor_property("layer_info_obj") for k in keys]
    names = [str(k) for k in keys]
    meta = json.load(open(GLAND + "orig_meta.json"))
    cur_h = OUT + "probe_cur_height.r16"
    cur_l = [OUT + "probe_cur_%s.r8" % n for n in names]
    ok = unreal.RTSShortsLandscapeLibrary.export_landscape_region(land, meta["i0"], meta["j0"], meta["i1"], meta["j1"],
                                                                 cur_h, infos, cur_l)
    cur = open(cur_h, "rb").read()
    rep["land"] = dict(export=ok, same_orig=cur == open(GLAND + "orig_height.r16", "rb").read(),
                       same_new=cur == open(GLAND + "new_height.r16", "rb").read())
    for n, p in zip(names, cur_l):
        b = open(p, "rb").read()
        rep["land"][n] = ("orig" if b == open(GLAND + "orig_%s.r8" % n, "rb").read() else
                          "new" if b == open(GLAND + "new_%s.r8" % n, "rb").read() else "OTHER")
    ltf = land.get_actor_transform()
    rep["land_tf"] = [ltf.translation.x, ltf.translation.y, ltf.translation.z, ltf.scale3d.x, ltf.scale3d.z]
    acts = []
    for a in eas().get_all_level_actors():
        loc = a.get_actor_location()
        d = math.hypot(loc.x - C[0], loc.y - C[1])
        cls = a.get_class().get_name()
        origin, ext = a.get_actor_bounds(False)
        big = ext.x > 3000 or ext.y > 3000
        if d > radius and not (big and abs(origin.x - C[0]) < ext.x + radius and abs(origin.y - C[1]) < ext.y + radius):
            continue
        if isinstance(a, (unreal.LandscapeProxy, unreal.InstancedFoliageActor)):
            continue
        e = dict(label=a.get_actor_label(), cls=cls, x=round(loc.x), y=round(loc.y), z=round(loc.z),
                 yaw=round(a.get_actor_rotation().yaw, 1), ext=[round(ext.x), round(ext.y), round(ext.z)],
                 folder=str(a.get_folder_path()), d=round(d))
        splines = a.get_components_by_class(unreal.SplineComponent)
        if splines:
            s = splines[0]
            n = s.get_number_of_spline_points()
            e["spline"] = [[round(v.x), round(v.y)] for v in
                           (s.get_location_at_spline_point(i, unreal.SplineCoordinateSpace.WORLD) for i in range(n))]
        isms = a.get_components_by_class(unreal.InstancedStaticMeshComponent)
        if isms:
            cnt = 0
            for c in isms:
                if c.get_instance_count():
                    cnt += len(c.get_instances_overlapping_sphere(unreal.Vector(C[0], C[1], 0), radius, True))
            e["inst_near"] = cnt
        acts.append(e)
    acts.sort(key=lambda e: e["d"])
    rep["actors"] = acts
    # height samples on a 10 m grid (landscape only)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    grid = []
    for i in range(-12, 13):
        row = []
        for j in range(-12, 13):
            x, y = C[0] + i * 1000.0, C[1] + j * 1000.0
            z = None
            ignore = []
            for _ in range(12):
                hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                             unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                             unreal.DrawDebugTrace.NONE, True)
                if hit is None:
                    break
                t = hit.to_tuple()
                if isinstance(t[9], unreal.LandscapeProxy):
                    z = round(t[4].z)
                    break
                ignore.append(t[9])
            row.append(z)
        grid.append(row)
    rep["heights_10m"] = grid
    json.dump(rep, open(OUT + "probe.json", "w"), indent=0)
    return "%d actors; land %s" % (len(acts), rep["land"])
