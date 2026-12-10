"""r8 (owner 2026-12-10): canal ramps on SK_Spreeinsel, applied to the LIVE map in the owner's editor.

The owner hand-edits this map, so r8 is a patch, never a rebuild (no step_* / clear_prefix here). The offline half
(spi_r8_plan.py) reads the exported landscape regions and the actor dump and writes Saved/SkirmishMaps/Spreeinsel/r8/
plan.json + patched region rasters; this module exports, then applies that plan:

    import sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import importlib, spi_r8_live as R; importlib.reload(R)
    R.export_regions()        # landscape heights + paint of the four spots -> r8/regions/*_before.*
    R.dump_instances()        # foot / chunk / backdrop instance positions -> r8/instances.json
    R.apply_plan()            # heights + paint, lanes, moves, deletes, decals (one undo transaction)

No `import os` (blocked in the bridge). Never saves; the map is saved as a lone call afterwards.
"""
import json
import math

import unreal

R8 = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/r8/"
LS = "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/DATA/%s_LayerInfo"
LAYERS = ("BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud")
CORNER, QUAD = -40950.0, 100.0
# landscape grid index boxes (i along world x, j along world y), east spot and its 180 degree twin (i -> 819 - i)
REGIONS = {"r1e": (234, 634, 505, 724), "r2e": (329, 514, 454, 619)}
for _k, (_a, _b, _c, _d) in list(REGIONS.items()):
    REGIONS[_k[:-1] + "w"] = (819 - _c, 819 - _d, 819 - _a, 819 - _b)


def _sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def _world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def landscape():
    for a in _sub().get_all_level_actors():
        if isinstance(a, unreal.Landscape):
            return a
    raise RuntimeError("no landscape")


def infos():
    return [unreal.load_asset(LS % n) for n in LAYERS]


def export_regions(tag="before"):
    ls = landscape()
    out = {}
    for name, (i0, j0, i1, j1) in REGIONS.items():
        hf = R8 + "regions/%s_%s.r16" % (name, tag)
        lfs = [R8 + "regions/%s_%s_%s.r8" % (name, tag, n) for n in LAYERS]
        ok = unreal.RTSShortsLandscapeLibrary.export_landscape_region(ls, i0, j0, i1, j1, hf, infos(), lfs)
        out[name] = ok
    unreal.log("R8 export %s %s grid %s" % (tag, out, unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(ls)))
    return out


def dump_instances():
    out = []
    for a in _sub().get_all_level_actors():
        lab = a.get_actor_label()
        if not lab.startswith(("SPI_Foot_", "SPI_Chunks_", "SPI_Ruin_Backdrop_", "SPI_Stone")):
            continue
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            for k in range(c.get_instance_count()):
                t = c.get_instance_transform(k, True)
                p = t.translation
                out.append([lab, c.get_name(), k, round(p.x, 1), round(p.y, 1), round(p.z, 1)])
    f = open(R8 + "instances.json", "w")
    f.write(json.dumps(out))
    f.close()
    unreal.log("R8 instances %d" % len(out))
    return len(out)


def by_label():
    return {a.get_actor_label(): a for a in _sub().get_all_level_actors()}


BOXES = [(-19500, 12500, 22000, 32000), (-9000, 7000, 9500, 22000)]      # east frame; the west twin is (-x, -y)


def dump_actors():
    """Every actor near the four spots (both halves) with bounds -> r8/actors.json."""
    out = []
    for a in _sub().get_all_level_actors():
        cls = a.get_class().get_name()
        if cls.startswith("Landscape") or cls in ("WorldSettings", "BlockingVolume", "NavMeshBoundsVolume",
                                                  "RecastNavMesh"):
            continue
        l = a.get_actor_location()
        for sg in (1, -1):
            x, y = sg * l.x, sg * l.y
            if any(x0 < x < x1 and y0 < y < y1 for x0, x1, y0, y1 in BOXES):
                o, e = a.get_actor_bounds(False)
                oc, ec = a.get_actor_bounds(True)
                r = a.get_actor_rotation()
                out.append({"label": a.get_actor_label(), "cls": cls, "x": l.x, "y": l.y, "z": l.z, "yaw": r.yaw,
                            "sg": sg, "b": [o.x, o.y, o.z, e.x, e.y, e.z], "bc": [oc.x, oc.y, oc.z, ec.x, ec.y, ec.z],
                            "folder": str(a.get_folder_path())})
                break
    f = open(R8 + "actors.json", "w")
    f.write(json.dumps(out))
    f.close()
    unreal.log("R8 actors %d" % len(out))
    return len(out)


def _spawn(cls, loc, rot):
    import sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
    import spi_map_build as S
    return S.actors_sub().spawn_actor_from_class(cls, loc, rot)


def apply_heights(plan):
    ls = landscape()
    res = {}
    for name in plan["regions"]:
        i0, j0, i1, j1 = REGIONS[name]
        hf = R8 + "regions/%s_after.r16" % name
        lfs = [R8 + "regions/%s_after_%s.r8" % (name, n) for n in LAYERS]
        res[name] = unreal.RTSShortsLandscapeLibrary.import_landscape_region(ls, i0, j0, i1, j1, hf, infos(), lfs)
    unreal.log("R8 heights %s" % res)
    return res


def apply_lanes(plan):
    acts = by_label()
    done = []
    for lab, pts in plan["lanes"].items():
        a = acts.get(lab)
        if a is None:
            raise RuntimeError("lane missing: " + lab)
        sp = a.get_component_by_class(unreal.SplineComponent)
        old = [sp.get_location_at_spline_point(i, unreal.SplineCoordinateSpace.WORLD)
               for i in range(sp.get_number_of_spline_points())]

        def old_z(x, y):
            return min(old, key=lambda q: (q.x - x) ** 2 + (q.y - y) ** 2).z
        sp.set_spline_points([unreal.Vector(p[0], p[1], p[2] if p[2] is not None else old_z(p[0], p[1])) for p in pts],
                             unreal.SplineCoordinateSpace.WORLD, True)
        sp.set_editor_property("spline_has_been_edited", True)
        width = a.get_editor_property("PathWidth")
        a.set_editor_property("PathWidth", width + 1.0)       # step_lanes: a width change rebuilds the path meshes
        a.set_editor_property("PathWidth", width)
        if hasattr(a, "rerun_construction_scripts"):
            a.rerun_construction_scripts()
        done.append(lab)
    unreal.log("R8 lanes %s" % done)
    return done


def apply_actors(plan):
    acts = by_label()
    moved, deleted, missing = 0, 0, []
    for lab, (x, y, z, yaw) in plan["move"].items():
        a = acts.get(lab)
        if a is None:
            missing.append(lab)
            continue
        a.set_actor_location(unreal.Vector(x, y, z), False, False)
        if yaw is not None:
            r = a.get_actor_rotation()
            a.set_actor_rotation(unreal.Rotator(r.roll, r.pitch, yaw), False)
        moved += 1
    for lab in plan["delete"]:
        a = acts.get(lab)
        if a is None:
            missing.append(lab)
            continue
        _sub().destroy_actor(a)
        deleted += 1
    unreal.log("R8 actors moved %d deleted %d missing %s" % (moved, deleted, missing))
    return moved, deleted, missing


def apply_instances(plan):
    """plan["instances"]: {actor label: [[k, x, y, z] or [k, None] (remove)]}; removals highest index first."""
    acts = by_label()
    n_move, n_del = 0, 0
    for lab, items in plan["instances"].items():
        a = acts.get(lab)
        if a is None:
            continue
        c = a.get_components_by_class(unreal.InstancedStaticMeshComponent)[0]
        for it in items:
            if it[1] is None:
                continue
            k = it[0]
            t = c.get_instance_transform(k, True)
            t.translation = unreal.Vector(it[1], it[2], it[3])
            c.update_instance_transform(k, t, True, True, True)
            n_move += 1
        dels = sorted([it[0] for it in items if it[1] is None], reverse=True)
        for k in dels:
            c.remove_instance(k)
            n_del += 1
    unreal.log("R8 instances moved %d removed %d" % (n_move, n_del))
    return n_move, n_del


DECAL_FOLDER = "Spreeinsel/Decals/r8"


def apply_decals(plan):
    """New r8 decals (SPI_Decal_r8_<kind>_NNNN), spawned exactly like spi_map_build.step_decals (pack decals use the
    matte map-local MI_SPI_Decal_* copies, resolved offline in the plan). Re-running replaces the previous r8 set."""
    acts = by_label()
    for lab in [l for l in acts if l.startswith("SPI_Decal_r8_")]:
        _sub().destroy_actor(acts[lab])
    n, missing = 0, set()
    mats = {}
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
        a.set_actor_label("SPI_Decal_r8_%s_%04d" % (e["kind"], i))
        a.set_folder_path(DECAL_FOLDER + "/" + e["kind"])
        n += 1
    unreal.log("R8 decals %d missing %s" % (n, sorted(missing)))
    return n, sorted(missing)


def load_plan():
    return json.load(open(R8 + "plan.json"))


def apply_plan(parts=("heights", "lanes", "actors", "instances")):
    plan = load_plan()
    out = {}
    # no undo transaction: a region import inside one holds every touched component twice (backup: r8/backup/)
    if "heights" in parts:
        out["heights"] = apply_heights(plan)
    if "lanes" in parts:
        out["lanes"] = apply_lanes(plan)
    if "actors" in parts:
        out["actors"] = apply_actors(plan)
    if "instances" in parts:
        out["instances"] = apply_instances(plan)
    if "decals" in parts:
        out["decals"] = apply_decals(plan)
    return out
