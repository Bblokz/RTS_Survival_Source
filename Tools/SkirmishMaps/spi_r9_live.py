"""r9 (owner 2026-12-10, "Yes, whole map"): the r8 ruin / road decal recipe carried over the whole of SK_Spreeinsel.

A live patch like r8 (the owner hand-edits this map): spi_r9_decals.py plans offline from the dump written here.

    import sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import importlib, spi_r9_live as R9; importlib.reload(R9)
    R9.dump_all()             # every actor (bounds, decal size/material), every lane's spline -> r9/dump.json,
                              # whole-landscape heights -> r9/heights.r16
    R9.apply_decals()         # r9/plan.json -> SPI_Decal_r9_<kind>_NNNN (re-running replaces the r9 set)

No `import os`. Never saves.
"""
import json

import unreal

R9 = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/r9/"
DECAL_FOLDER = "Spreeinsel/Decals/r9"
SKIP = ("WorldSettings", "BlockingVolume", "NavMeshBoundsVolume", "RecastNavMesh", "Brush", "DefaultPhysicsVolume")


def _sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _spawn(cls, loc, rot):
    import sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import spi_map_build as S
    return S.actors_sub().spawn_actor_from_class(cls, loc, rot)


def dump_all():
    acts, lanes, ls = [], [], None
    for a in _sub().get_all_level_actors():
        cls = a.get_class().get_name()
        if isinstance(a, unreal.Landscape):
            ls = a
            continue
        if cls.startswith("Landscape") or cls in SKIP:
            continue
        l, r = a.get_actor_location(), a.get_actor_rotation()
        e = {"label": a.get_actor_label(), "cls": cls, "x": round(l.x, 1), "y": round(l.y, 1), "z": round(l.z, 1),
             "yaw": round(r.yaw, 2), "folder": str(a.get_folder_path())}
        if isinstance(a, unreal.DecalActor):
            c = a.decal
            s = c.get_editor_property("decal_size")
            m = c.get_decal_material()
            e["decal"] = [round(s.x, 1), round(s.y * 2.0, 1), round(s.z * 2.0, 1), m.get_path_name() if m else ""]
        else:
            o, x = a.get_actor_bounds(True)
            e["bc"] = [round(o.x, 1), round(o.y, 1), round(o.z, 1), round(x.x, 1), round(x.y, 1), round(x.z, 1)]
        sp = a.get_component_by_class(unreal.SplineComponent) if cls.startswith("BP_GroundPathSpline") else None
        if sp is not None:
            L = sp.get_spline_length()
            pts, k = [], 0.0
            while k < L:
                v = sp.get_location_at_distance_along_spline(k, unreal.SplineCoordinateSpace.WORLD)
                pts.append([round(v.x, 1), round(v.y, 1)])
                k += 200.0
            v = sp.get_location_at_distance_along_spline(L, unreal.SplineCoordinateSpace.WORLD)
            pts.append([round(v.x, 1), round(v.y, 1)])
            w = 0.0
            try:
                w = float(a.get_editor_property("PathWidth"))
            except Exception:
                pass
            lanes.append({"label": e["label"], "cls": cls, "width": w, "pts": pts})
        acts.append(e)
    f = open(R9 + "dump.json", "w")
    f.write(json.dumps({"actors": acts, "lanes": lanes}))
    f.close()
    ok = unreal.RTSShortsLandscapeLibrary.export_landscape_region(ls, 0, 0, 819, 819, R9 + "heights.r16", [], [])
    unreal.log("R9 dump actors %d lanes %d heights %s" % (len(acts), len(lanes), ok))
    return len(acts), len(lanes), ok


def apply_decals():
    plan = json.load(open(R9 + "plan.json"))
    acts = {a.get_actor_label(): a for a in _sub().get_all_level_actors()}
    for lab in [l for l in acts if l.startswith("SPI_Decal_r9_")]:
        _sub().destroy_actor(acts[lab])
    n, missing, mats = 0, set(), {}
    for i, e in enumerate(plan["decals"]):
        if e["mat"] not in mats:
            mats[e["mat"]] = unreal.load_asset(e["mat"])
        m = mats[e["mat"]]
        if m is None:
            missing.add(e["mat"])
            continue
        a = _spawn(unreal.DecalActor, unreal.Vector(e["x"], e["y"], e["z"] + 20.0), unreal.Rotator(0.0, -90.0, e["yaw"]))
        c = a.decal
        c.set_decal_material(m)
        c.set_editor_property("decal_size", unreal.Vector(float(e.get("depth", 160.0)), e["size"] / 2.0,
                                                          e.get("size2", e["size"]) / 2.0))
        c.set_editor_property("sort_order", int(e.get("sort", 1)))
        c.set_fade_screen_size(0.003)
        if "color" in e:
            c.set_editor_property("decal_color", unreal.LinearColor(*e["color"]))
        a.set_actor_label("SPI_Decal_r9_%s_%04d" % (e["kind"], i))
        a.set_folder_path(DECAL_FOLDER + "/" + e["kind"])
        n += 1
    unreal.log("R9 decals %d missing %s" % (n, sorted(missing)))
    return n, sorted(missing)
