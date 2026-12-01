"""Ger_Berlin: Tiergarten boulevard airstrip + star roundabout, version C "Behelfspiste" (owner pick 2026-12-01).

Sheet Docs/Concepts/BerlinBoulevard/v01/BerlinBoulevard_v01_C.png, doc Source/Docs/Environment/BerlinBoulevard.md,
geometry boulevard_layout.py (copied from the concept's blvd_versions.py VERSIONS[2]).

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard")
    import boulevard_place as bp; importlib.reload(bp)
    bp.place()            # all map edits; idempotent; saves NOTHING (the main thread saves the map)
    bp.survey()           # dry: what the clear and the landscape step would do, no changes

place() order:
  1. delete every BLV_ actor (own actors only)
  2. clear the footprint (boulevard_layout.in_cleared: 60 m corridor, ring + 9 m, arm clear zones, set pieces):
     every ruin / dress actor (RUIN_, FOOT_, DET_, BER_, FURN_, ruin/cover/hedgehog/log/furniture classes) whose mesh
     bounds touch it, every ISM/HISM instance (any mesh) of the instance
     containers whose mesh bounds touch it, attached nav blockers, rubble/debris decals in it, crater decals on the
     paved shape, under the set pieces and the column; trees out to 45 m are felled (stumps). Written to Saved/BerlinPOI/boulevard/removed.json (fresh per
     run on an unmodified map, merged on a same-session re-run); undo_removed() puts it all back (tested 2026-12-01).
  3. landscape (region export/import, RTSShortsLandscapeLibrary): the paved shape + island levelled toward a 20 m
     low-pass (+5 cm, clamped +-50 cm), BerlinCobble on the paved shape, churned mud/scrub on the felled verges, lawn
     scrub on the island. The originals are written ONCE to Saved/BerlinPOI/boulevard/land/ and every run computes from
     them; the Reichstag forecourt keep-out, the Gate, every ruin and every Mission/RT_ actor (+3 m, 5 m ramp) are
     masked out of heights and paint.
  4. spawn: stumps where trees were felled, the Victory column + banner, wind sock, white lamp stumps, edge dashes,
     landing T, 3 revetments with parked Il-2s, fuel dump, ZIL fuel truck, 2 Bofors flak positions (Rus_BXP_Bofors,
     owner 2) in sandbag rings, the Storch wreck, the south-verge log row, and BLV_Strongpoint with one Mosin squad.
Labels BLV_*, outliner folder Berlin/POI_Boulevard.

-nullrhi traps (2026-12-01): EditorActorSubsystem.spawn_actor_from_class for a NATIVE class crashes (viewport placement
divides by zero); spawn_actor_from_object with a Blueprint or StaticMesh asset is fine (actor factory path). Native
classes (EnemyStrongpoint) are duplicated from an existing level actor and reset.
"""
import hashlib
import importlib
import json
import math
import os
import random
import struct
import sys

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard"
sys.path.insert(0, HERE)
import boulevard_layout as L  # noqa: E402
importlib.reload(L)

LAND_DIR = L.SAVED + "land/"
REMOVED = L.SAVED + "removed.json"

# ---------------------------------------------------------------- assets
G = "/Game/RTS_Survival/"
A = {
    "stump": G + "Meshes/Nature/Trees/DeadTrees/SM_RTS_DeadTree_Stump",
    "log": G + "Blueprints/Environment/DestructableEnvActor/NaturalCover/Logs/BP_Cover_DeadTreeLog_%02d",
    "barrels": [G + "Blueprints/Environment/DestructableEnvActor/Airport/BP_Airport_Dest_BarrelStack",
                G + "Blueprints/Environment/DestructableEnvActor/Airport/BP_Airport_Dest_BarrelStack2",
                G + "Blueprints/Environment/DestructableEnvActor/Airport/BP_Airport_Dest_BarrelStack3"],
    "drums": G + "Blueprints/Environment/Prypyat/Airfield/Blueprints/BP_Prypyat_FuelDrums",
    "zil_chassis": G + "Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/Meshes/SK_Zil_Chasis",
    "zil_hull": G + "Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/Meshes/SM_Hull_Zil",
    "barrel_mesh": G + "Blueprints/Environment/DestructableEnvActor/Airport/meshes/SM_Airport_Barrel_Stack_2",
    "bofors": G + "Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_Bofors",
    "banner": G + "Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/SM_Rus_SovietBanner",
    "banner_holder": G + "Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/SM_RusBannerHolder",
    # new (boulevard_assets.py)
    # destructible (boulevard_column_bp.py): ruin-kit sink death, straight down 350 cm, stays
    "column": L.HOME + "/BP_BLV_VictoryColumn",
    "lamp": L.HOME + "/SM_BLV_LampStump",
    "dash": L.HOME + "/SM_BLV_RunwayDash",
    "landing_t": L.HOME + "/SM_BLV_LandingT",
    "revetment": L.HOME + "/SM_BLV_Revetment",
    "il2": L.HOME + "/SM_BLV_Il2_Parked",
    # destructible bay (owner, 2026-12-01): BP_BLV_Revetment sinks 400 cm, BP_BLV_Il2Parked explodes and sinks 450 cm
    "revetment_bp": L.HOME + "/BP_BLV_Revetment",
    "il2_bp": L.HOME + "/BP_BLV_Il2Parked",
    "storch": L.HOME + "/SM_BLV_StorchWreck",
    "windsock": L.HOME + "/SM_BLV_WindSock",
    "flak_ring": L.HOME + "/SM_BLV_FlakSandbagRing",
}
STRONGPOINT_SOURCES = ("RY_Strongpoint", "FORGE_Strongpoint")

# ---------------------------------------------------------------- clearing rules (resume 2026-12-01: full clear)
# The cleared footprint is boulevard_layout.in_cleared(): 60 m corridor, ring + 9 m, arm clear zones, set pieces.
# Removed: every ruin / dress actor whose mesh bounds touch it, every ISM/HISM instance (any mesh) of a plain instance
# container (BER_ISM_*, DET_I_*, FOOT_*, foliage) whose mesh bounds touch it, the nav blockers attached to removed
# actors, rubble/debris decals in it and crater decals on the paved shape. Trees in the 45 m band are felled (stumps).
TREE_CLASSES = ("BP_Scorch_Dest_DeadTree_C", "BP_Scorch_Dest_DeadWillow_C")
DRESS_LABELS = ("RUIN_", "FOOT_", "DET_", "BER_", "FURN_")
DRESS_CLASSES = ("BP_BerlinRuin_", "BP_BerlinCover", "BP_BerlinFurn_", "BP_Scorch_", "BP_Military_Dest_",
                 "BP_Cover_", "BP_Civilian_Dest_", "BP_Prypyat_", "BP_Airport_Dest_", "Dest_SovietFlag",
                 "BP_Env_Destroyed", "BP_Tree_Stump")
KEEP_CLASSES = ("NiagaraActor", "RTS_BP_NavBlocker", "DecalActor")   # ambient litter stays; blockers go with parents
INSTANCE_OWNER_CLASSES = ("Actor", "InstancedFoliageActor", "StaticMeshActor")
DECAL_FOLDERS = ("/debris", "/Rubble/", "/furndebris", "/furn_scene", "/furn_debris")
CRATER_FOLDERS = ("/crater", "/rt_crater", "/map_crater")
PAVED_CLEAR_MARGIN = 150.0
COLUMN_CLEAR_R = 1400.0          # column base 23.7 m wide + margin


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def eas():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def all_actors():
    return eas().get_all_level_actors()


def by_label():
    return {a.get_actor_label(): a for a in all_actors()}


def ground(x, y):
    """Landscape height (cm); every non-landscape hit is skipped."""
    ignore = []
    for _ in range(16):
        hit = unreal.SystemLibrary.line_trace_single(world(), unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                     unreal.DrawDebugTrace.NONE, True)
        if hit is None:
            return 0.0
        t = hit.to_tuple()
        if isinstance(t[9], unreal.LandscapeProxy):
            return t[4].z
        ignore.append(t[9])
    return 0.0


def ground_min(x, y, r, yaw=0.0, n=3):
    zs = []
    for i in range(-n, n + 1):
        for j in range(-n, n + 1):
            zs.append(ground(x + r * i / n, y + r * j / n))
    return min(zs), max(zs)


def protected(actor):
    label = actor.get_actor_label()
    folder = str(actor.get_folder_path())
    return label.startswith(L.PROTECT_PREFIXES) or folder.startswith(L.PROTECT_FOLDERS)


# ---------------------------------------------------------------- footprints of the set pieces (boulevard_layout)
def footprints():
    return L.piece_rects()


def in_footprint(x, y, fps, margin=0.0):
    return any(L.rect_dist(r, x, y) <= margin for _k, r in fps)


# ---------------------------------------------------------------- 1. own actors
def clear_own():
    n = 0
    for a in all_actors():
        if a.get_actor_label().startswith(L.PFX):
            eas().destroy_actor(a)
            n += 1
    return n


# ---------------------------------------------------------------- 2. clearing
def _xf(a):
    l, r, s = a.get_actor_location(), a.get_actor_rotation(), a.get_actor_scale3d()
    return [round(l.x, 1), round(l.y, 1), round(l.z, 1), round(r.roll, 2), round(r.pitch, 2), round(r.yaw, 2),
            round(s.x, 3), round(s.y, 3), round(s.z, 3)]


_MESH_BOX = {}


def _mesh_box(mesh):
    key = mesh.get_path_name()
    if key not in _MESH_BOX:
        b = mesh.get_bounding_box()
        _MESH_BOX[key] = ((b.min.x, b.min.y, b.min.z), (b.max.x, b.max.y, b.max.z))
    return _MESH_BOX[key]


def _xf_points(xf, box):
    lo, hi = box
    zc = (lo[2] + hi[2]) / 2
    out = []
    for x, y in L.box_points(lo, hi):
        w = xf.transform_location(unreal.Vector(x, y, zc))
        out.append((w.x, w.y))
    return out


def _near_box(x, y, pad):
    b = L.CLEARED_BOX
    return b[0] - pad <= x <= b[1] + pad and b[2] - pad <= y <= b[3] + pad


def actor_points(a):
    """World (x, y) samples over the actor's static mesh bounds (oriented), or its AABB when it has no mesh."""
    pts = []
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        if isinstance(c, unreal.InstancedStaticMeshComponent) or c.static_mesh is None:
            continue
        pts += _xf_points(c.get_world_transform(), _mesh_box(c.static_mesh))
    if not pts:
        o, e = a.get_actor_bounds(False)
        if e.x > 0 or e.y > 0:
            pts = [(o.x + x, o.y + y) for x, y in L.box_points((-e.x, -e.y), (e.x, e.y))]
    l = a.get_actor_location()
    return pts + [(l.x, l.y)]


def is_dress(a, label, cls):
    if cls.startswith(KEEP_CLASSES):
        return False
    return label.startswith(DRESS_LABELS) or cls.startswith(DRESS_CLASSES)


def instance_owner(a, cls):
    return cls in INSTANCE_OWNER_CLASSES and bool(a.get_components_by_class(unreal.InstancedStaticMeshComponent))


def _instance_hits(a, label):
    out = []
    for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
        mesh = comp.static_mesh
        if mesh is None:
            continue
        box = _mesh_box(mesh)
        rad = max(abs(v) for v in box[0] + box[1])
        for i in range(comp.get_instance_count()):
            t = comp.get_instance_transform(i, True)
            q = (t.translation.x, t.translation.y)
            sc = max(abs(t.scale3d.x), abs(t.scale3d.y), abs(t.scale3d.z))
            if not _near_box(q[0], q[1], rad * sc):
                continue
            if L.in_keepout(q):
                continue
            if not (L.in_cleared(q) or L.touches_cleared(_xf_points(t, box))):
                continue
            r = t.rotation.rotator()
            out.append((a, comp, i, {
                "owner": label, "comp": comp.get_name(), "mesh": mesh.get_path_name(), "i": i,
                "loc": [t.translation.x, t.translation.y, t.translation.z],
                "rot": [r.roll, r.pitch, r.yaw], "scale": [t.scale3d.x, t.scale3d.y, t.scale3d.z]}))
    return out


def collect():
    """What the clear removes, from the live map.
    Returns (actors, instances, decals, felled_tree_points, kept); kept lists the non-dress actors that stand in the
    cleared footprint and stay (label, class)."""
    actors, instances, decals, felled_pts, kept = [], [], [], [], []
    for a in all_actors():
        label = a.get_actor_label()
        if label.startswith(L.PFX) or protected(a) or isinstance(a, (unreal.LandscapeProxy, unreal.RecastNavMesh)):
            continue
        cls = a.get_class().get_name()
        loc = a.get_actor_location()
        p = (loc.x, loc.y)
        if instance_owner(a, cls):
            instances += _instance_hits(a, label)
            continue
        if not _near_box(p[0], p[1], 8000.0):
            continue
        if cls == "DecalActor":
            folder = str(a.get_folder_path())
            if L.in_keepout(p) or p[1] > L.Y_EAST:
                continue
            if any(k in folder for k in DECAL_FOLDERS) and L.in_cleared(p):
                decals.append(a)
            elif any(k in folder for k in CRATER_FOLDERS) and (
                    L.paved_dist(p) <= PAVED_CLEAR_MARGIN or in_footprint(p[0], p[1], L.piece_rects()) or
                    math.hypot(p[0] - L.STERN[0], p[1] - L.STERN[1]) <= COLUMN_CLEAR_R):
                decals.append(a)
            continue
        if L.in_keepout(p):
            continue
        if cls in TREE_CLASSES:
            if p[1] <= L.Y_EAST and (L.felled(p) or L.in_cleared(p)):
                actors.append(a)
                felled_pts.append((p[0], p[1], loc.z, a.get_actor_rotation().yaw))
            continue
        if is_dress(a, label, cls):
            if L.touches_cleared(actor_points(a)):
                actors.append(a)
            continue
        if L.in_cleared(p) and not cls.startswith("RTS_BP_NavBlocker") and a.get_attach_parent_actor() is None:
            kept.append((label, cls))
    gone = set(a.get_actor_label() for a in actors)
    # nav blockers (and any other attached helper) go with the actor they are attached to
    for a in all_actors():
        par = a.get_attach_parent_actor()
        if par is not None and par.get_actor_label() in gone and a.get_actor_label() not in gone and \
                not a.get_actor_label().startswith(L.PFX) and not protected(a):
            actors.append(a)
            gone.add(a.get_actor_label())
    return actors, instances, decals, felled_pts, kept


def _write_removed(new_actors, new_instances, felled_pts, merge):
    """Saved/BerlinPOI/boulevard/removed.json: fresh per dry run (the map is loaded unmodified); merged only when
    place() runs again in the same session (own actors were already there)."""
    data = {"actors": {}, "instances": [], "felled": []}
    if not new_actors and not new_instances and not felled_pts and os.path.exists(REMOVED):
        return json.load(open(REMOVED))       # nothing removed now (a retry): keep the record as it is
    if merge and os.path.exists(REMOVED):
        data = json.load(open(REMOVED))
    elif os.path.exists(REMOVED):
        os.replace(REMOVED, REMOVED[:-5] + "_prev.json")
    for rec in new_actors:
        data["actors"].setdefault(rec["label"], rec)
    keys = {(r["owner"], r["comp"], r["mesh"], round(r["loc"][0]), round(r["loc"][1])) for r in data["instances"]}
    for rec in new_instances:
        k = (rec["owner"], rec["comp"], rec["mesh"], round(rec["loc"][0]), round(rec["loc"][1]))
        if k not in keys:
            data["instances"].append(rec)
            keys.add(k)
    have = {(round(f[0]), round(f[1])) for f in data["felled"]}
    for f in felled_pts:
        if (round(f[0]), round(f[1])) not in have:
            data["felled"].append([round(f[0], 1), round(f[1], 1), round(f[2], 1), round(f[3], 1)])
    os.makedirs(L.SAVED, exist_ok=True)
    with open(REMOVED, "w") as fh:
        json.dump(data, fh, indent=1)
    return data


def _actor_record(a):
    rec = {"label": a.get_actor_label(), "class": a.get_class().get_path_name(), "xf": _xf(a),
           "folder": str(a.get_folder_path()),
           "children": [c.get_actor_label() for c in a.get_attached_actors()]}
    par = a.get_attach_parent_actor()
    if par is not None:
        rec["parent"] = par.get_actor_label()
    if isinstance(a, unreal.DecalActor):
        m = a.decal.get_decal_material()
        rec["decal_material"] = m.get_path_name() if m else None
        s = a.decal.get_editor_property("decal_size")
        rec["decal_size"] = [s.x, s.y, s.z]
    return rec


def clear_dress(dry=False, merge=False):
    actors, instances, decals, felled_pts, kept = collect()
    recs = [_actor_record(a) for a in actors + decals]
    by_kind = {}
    for a in actors:
        k = a.get_class().get_name()
        by_kind[k] = by_kind.get(k, 0) + 1
    by_owner = {}
    for _a, _c, _i, rec in instances:
        by_owner[rec["owner"]] = by_owner.get(rec["owner"], 0) + 1
    summary = {"actors": len(actors), "decals": len(decals), "instances": len(instances),
               "felled_trees": len(felled_pts), "by_class": by_kind, "instances_by_owner": by_owner,
               "kept_in_footprint": sorted(set(kept))}
    if dry:
        summary["labels"] = sorted(r["label"] for r in recs if not r["class"].endswith("DecalActor"))
        return summary, felled_pts
    _write_removed(recs, [i[3] for i in instances], felled_pts, merge)
    groups = {}
    for a, comp, i, _rec in instances:
        groups.setdefault((a.get_actor_label(), comp.get_name()), (a, comp, []))[2].append(i)
    removed_i = 0
    for (_lb, _cn), (a, comp, idx) in groups.items():
        a.modify()
        comp.modify()
        for index in sorted(set(idx), reverse=True):
            removed_i += 1 if comp.remove_instance(index) else 0
    gone = 0
    for a in actors + decals:
        try:
            if eas().destroy_actor(a):
                gone += 1
        except Exception:
            pass        # already gone (destroyed with its parent, or by another POI's place())
    summary["destroyed"] = gone
    summary["instances_removed"] = removed_i
    return summary, felled_pts


def undo_removed(remove_own=True, restore_land=True):
    """Undo the boulevard on a map that has it: deletes the BLV_ actors, re-adds the recorded ISM/HISM instances,
    respawns the recorded actors (Blueprints at their transform, label, folder; decals from their material and size;
    the attached nav blockers come back with their parent Blueprint, others are re-attached) and writes the original landscape region back."""
    data = json.load(open(REMOVED))
    if remove_own:
        clear_own()
    acts = by_label()
    n_i = n_a = n_d = 0
    for rec in data["instances"]:
        a = acts.get(rec["owner"])
        if a is None:
            continue
        comp = next((c for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent)
                     if c.get_name() == rec["comp"]), None)
        if comp is None:
            continue
        tf = unreal.Transform(unreal.Vector(*rec["loc"]), unreal.Rotator(*rec["rot"]), unreal.Vector(*rec["scale"]))
        comp.modify()
        comp.add_instance(tf, True)
        n_i += 1
    made = {}
    for label, rec in data["actors"].items():
        if label in acts:
            continue
        if rec.get("parent") in data["actors"]:
            continue        # a helper (nav blocker) the parent Blueprint spawns again by itself
        x = rec["xf"]
        loc, rot = unreal.Vector(x[0], x[1], x[2]), unreal.Rotator(x[3], x[4], x[5])
        if rec["class"].endswith("DecalActor"):
            mat = unreal.load_asset(rec["decal_material"]) if rec.get("decal_material") else None
            if mat is None:
                continue
            a = eas().spawn_actor_from_object(mat, loc, rot)
            if a is None:
                continue
            a.decal.set_editor_property("decal_size", unreal.Vector(*rec["decal_size"]))
            n_d += 1
        else:
            bp = unreal.load_asset(rec["class"].rsplit(".", 1)[0])
            if bp is None:
                continue
            a = eas().spawn_actor_from_object(bp, loc, rot)
            if a is None:
                continue
            n_a += 1
        a.set_actor_scale3d(unreal.Vector(x[6], x[7], x[8]))
        a.set_actor_label(label)
        a.set_folder_path(rec["folder"])
        made[label] = a
    for label, rec in data["actors"].items():
        par = rec.get("parent")
        if label in made and par:
            p = made.get(par) or acts.get(par)
            if p is not None:
                made[label].attach_to_actor(p, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                                            unreal.AttachmentRule.KEEP_WORLD, False)
    out = {"instances": n_i, "actors": n_a, "decals": n_d}
    if restore_land:
        lnd = landscape()
        names, infos = _layer_infos(lnd)
        i0, j0, i1, j1, _t, _s = _region_ij(lnd)
        out["land"] = unreal.RTSShortsLandscapeLibrary.import_landscape_region(
            lnd, i0, j0, i1, j1, LAND_DIR + "orig_height.r16", infos, [LAND_DIR + "orig_%s.r8" % n for n in names])
    print("undo:", out)
    return out


# ---------------------------------------------------------------- 3. landscape
def landscape():
    return [a for a in all_actors() if isinstance(a, unreal.LandscapeProxy)][0]


def _blur(vals, nx, ny, r):
    """Separable box blur x3 (edge clamp) of a row-major (j * nx + i) float list."""
    out = list(vals)
    for _ in range(3):
        tmp = [0.0] * (nx * ny)
        for j in range(ny):
            row = out[j * nx:(j + 1) * nx]
            pre = [0.0]
            for v in [row[0]] * r + row + [row[-1]] * r:
                pre.append(pre[-1] + v)
            w = 2 * r + 1
            for i in range(nx):
                tmp[j * nx + i] = (pre[i + w] - pre[i]) / w
        out2 = [0.0] * (nx * ny)
        for i in range(nx):
            col = [tmp[j * nx + i] for j in range(ny)]
            pre = [0.0]
            for v in [col[0]] * r + col + [col[-1]] * r:
                pre.append(pre[-1] + v)
            w = 2 * r + 1
            for j in range(ny):
                out2[j * nx + i] = (pre[j + w] - pre[j]) / w
        out = out2
    return out


def _smooth(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


REGION = (-13800.0, 9200.0, -43600.0, -9300.0)      # x0, x1, y0, y1 (cm): paved shape + felled band + blends
MASK_PAD = 300.0
MASK_RAMP = 500.0
DZ_MAX = 50.0
DZ_RAISE = 5.0
LOWPASS_R = 20                                      # cells (1 m): 20 m box x3


def protect_boxes():
    boxes = []
    for a in all_actors():
        c = a.get_class().get_name()
        if isinstance(a, (unreal.LandscapeProxy, unreal.RecastNavMesh)) or c in ("DecalActor", "NiagaraActor"):
            continue
        keep = (c.startswith(("BP_BerlinRuin_", "BP_BrandenburgGateRuin", "BP_ReichstagRuin", "Rus_", "RTS_BP_EmbTurret"))
                or protected(a))
        if not keep:
            continue
        o, e = a.get_actor_bounds(False)
        if e.x > 8000 or e.y > 8000:
            l = a.get_actor_location()
            o, e = l, unreal.Vector(300, 300, 300)
        if o.x + e.x < REGION[0] - 1000 or o.x - e.x > REGION[1] + 1000 or o.y + e.y < REGION[2] - 1000 or \
                o.y - e.y > REGION[3] + 1000:
            continue
        boxes.append((o.x - e.x, o.x + e.x, o.y - e.y, o.y + e.y, a.get_actor_label()))
    k = L.REICHSTAG_KEEPOUT
    boxes.append((k[0], k[1], k[2], k[3], "reichstag_keepout"))
    return boxes


def _mask(x, y, boxes):
    d = 1e9
    for b in boxes:
        dx = max(b[0] - x, 0.0, x - b[1])
        dy = max(b[2] - y, 0.0, y - b[3])
        d = min(d, math.hypot(dx, dy))
        if d <= MASK_PAD:
            return 0.0
    return _smooth((d - MASK_PAD) / MASK_RAMP)


def felled_dist(p):
    d = L.axis_dist(p)[0] - L.HALF_FELL
    d = min(d, math.hypot(p[0] - L.STERN[0], p[1] - L.STERN[1]) - (L.R_RING + 900.0))
    for a in L.ARMS:
        if a != "E":
            d = min(d, L.arm_dist(p, a)[0] - L.ARM_CLEAR)
    return d


def _region_ij(land):
    ltf = land.get_actor_transform()
    t, s = ltf.translation, ltf.scale3d
    i0 = int(math.floor((REGION[0] - t.x) / s.x))
    i1 = int(math.ceil((REGION[1] - t.x) / s.x))
    j0 = int(math.floor((REGION[2] - t.y) / s.y))
    j1 = int(math.ceil((REGION[3] - t.y) / s.y))
    return i0, j0, i1, j1, t, s


def _layer_infos(land):
    tl = land.get_editor_property("target_layers")
    names = [str(k) for k in tl.keys()]
    infos = [tl[k].get_editor_property("layer_info_obj") for k in tl.keys()]
    return names, infos


def _sha(path):
    return hashlib.sha1(open(path, "rb").read()).hexdigest()


def land_compute(land, orig_h, orig_w, cur_h, cur_w, names, i0, j0, nx, ny, t, s, boxes):
    """New heights + weights. The cells this POI owns (paved shape, island, felled verges, outside the masks) are
    computed from the ORIGINAL ground, so a re-run never compounds; every other cell keeps the CURRENT value (another
    POI may have edited an overlapping corner). Returns (heights, weights dict, stats)."""
    zcm = [(h - 32768) * s.z / 128.0 for h in orig_h]
    low = _blur(zcm, nx, ny, LOWPASS_R)
    new_h = list(cur_h)
    new_w = {n: list(cur_w[n]) for n in names}
    st = {"changed_h": 0, "dz_min": 0.0, "dz_max": 0.0, "painted": 0, "masked": 0}
    for j in range(ny):
        y = t.y + (j0 + j) * s.y
        for i in range(nx):
            x = t.x + (i0 + i) * s.x
            p = (x, y)
            pd = L.paved_dist(p)
            r = math.hypot(x - L.STERN[0], y - L.STERN[1])
            island = r < L.R_ISLAND
            fd = felled_dist(p)
            if pd > 400.0 and fd > 700.0 and not island:
                continue
            m = _mask(x, y, boxes)
            if m <= 0.0:
                st["masked"] += 1
                continue
            idx = j * nx + i
            # heights: paved shape + island
            flat_d = min(pd, r - L.R_ISLAND)
            fs = _smooth((150.0 - flat_d) / 300.0) * m
            if fs > 0.0:
                dz = max(-DZ_MAX, min(DZ_MAX, low[idx] + DZ_RAISE - zcm[idx])) * fs
                nh = max(0, min(65535, int(round(orig_h[idx] + dz * 128.0 / s.z))))
                if nh != cur_h[idx]:
                    st["changed_h"] += 1
                new_h[idx] = nh
                st["dz_min"] = min(st["dz_min"], dz)
                st["dz_max"] = max(st["dz_max"], dz)
            # paint
            ps = _smooth((100.0 - pd) / 200.0) * m
            cs = _smooth((300.0 - fd) / 600.0) * (1.0 - ps) * m * 0.7
            ls = (_smooth((L.R_ISLAND - 150.0 - r) / 300.0) if r < L.R_ISLAND + 150.0 else 0.0) * m
            if ps <= 0.0 and cs <= 0.0 and ls <= 0.0:
                continue
            w = {n: orig_w[n][idx] / 255.0 for n in names}
            keep = (1.0 - ps) * (1.0 - cs) * (1.0 - ls)
            for n in names:
                w[n] *= keep
            w["BerlinCobble"] += ps * 0.92
            w["BerlinAsh"] += ps * 0.08
            w["BerlinMud"] += cs * 0.55 + ls * 0.35
            w["BerlinScrub"] += cs * 0.45 + ls * 0.65
            tot = sum(w.values())
            if tot <= 0:
                continue
            ints = {n: int(round(255.0 * w[n] / tot)) for n in names}
            diff = 255 - sum(ints.values())
            top = max(names, key=lambda n: ints[n])
            ints[top] += diff
            for n in names:
                new_w[n][idx] = ints[n]
            st["painted"] += 1
    return new_h, new_w, st


def land(dry=False):
    lnd = landscape()
    names, infos = _layer_infos(lnd)
    i0, j0, i1, j1, t, s = _region_ij(lnd)
    nx, ny = i1 - i0 + 1, j1 - j0 + 1
    os.makedirs(LAND_DIR, exist_ok=True)
    meta_path = LAND_DIR + "meta.json"
    cur_hf = LAND_DIR + "current_height.r16"
    cur_lf = [LAND_DIR + "current_%s.r8" % n for n in names]
    if not unreal.RTSShortsLandscapeLibrary.export_landscape_region(lnd, i0, j0, i1, j1, cur_hf, infos, cur_lf):
        raise RuntimeError("landscape export failed")
    cur_sig = [_sha(cur_hf)] + [_sha(f) for f in cur_lf]
    meta = json.load(open(meta_path)) if os.path.exists(meta_path) else None
    if meta and meta.get("region") == [i0, j0, i1, j1] and meta.get("new_sig") == cur_sig:
        return {"state": "already applied (current == saved result)", "region": [i0, j0, i1, j1]}
    orig_hf = LAND_DIR + "orig_height.r16"
    orig_lf = [LAND_DIR + "orig_%s.r8" % n for n in names]
    if not all(os.path.exists(f) for f in [orig_hf] + orig_lf):
        # first run ever (the map as loaded, unmodified): keep it as the original. Never overwritten afterwards.
        for src, dst in zip([cur_hf] + cur_lf, [orig_hf] + orig_lf):
            if not os.path.exists(dst):
                open(dst, "wb").write(open(src, "rb").read())
        meta = {"region": [i0, j0, i1, j1], "layers": names, "orig_sig": cur_sig}
    if meta is None or meta.get("region") != [i0, j0, i1, j1] or meta.get("layers") != names:
        raise RuntimeError("land(): region/layers differ from the saved originals in %s" % LAND_DIR)
    if not os.path.exists(LAND_DIR + "ground_probe_original.json"):
        _ground_probe_original(t, s)
    orig_h = list(struct.unpack("<%dH" % (nx * ny), open(orig_hf, "rb").read()))
    orig_w = {n: list(open(f, "rb").read()) for n, f in zip(names, orig_lf)}
    cur_h = list(struct.unpack("<%dH" % (nx * ny), open(cur_hf, "rb").read()))
    cur_w = {n: list(open(f, "rb").read()) for n, f in zip(names, cur_lf)}
    st0 = {"base": "original" if cur_sig == meta.get("orig_sig") else "original on own cells, current elsewhere"}
    boxes = protect_boxes()
    new_h, new_w, st = land_compute(lnd, orig_h, orig_w, cur_h, cur_w, names, i0, j0, nx, ny, t, s, boxes)
    st.update(st0)
    st["region"] = [i0, j0, i1, j1]
    st["mask_boxes"] = len(boxes)
    if dry:
        return st
    new_hf = LAND_DIR + "new_height.r16"
    new_lf = [LAND_DIR + "new_%s.r8" % n for n in names]
    open(new_hf, "wb").write(struct.pack("<%dH" % (nx * ny), *new_h))
    for n, f in zip(names, new_lf):
        open(f, "wb").write(bytes(new_w[n]))
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(lnd, i0, j0, i1, j1, new_hf, infos, new_lf)
    st["import"] = ok
    # signature of what the landscape holds now (re-export: the import may round differently from our files)
    chk_hf, chk_lf = LAND_DIR + "check_height.r16", [LAND_DIR + "check_%s.r8" % n for n in names]
    unreal.RTSShortsLandscapeLibrary.export_landscape_region(lnd, i0, j0, i1, j1, chk_hf, infos, chk_lf)
    meta["new_sig"] = [_sha(chk_hf)] + [_sha(f) for f in chk_lf]
    meta["stats"] = st
    json.dump(meta, open(meta_path, "w"), indent=1)
    return st


def _ground_probe_original(t, s):
    """Ground z under every protected actor near the strip, before the first landscape edit (boulevard_check)."""
    probe = {}
    for a in all_actors():
        lb = a.get_actor_label()
        if not (lb.startswith(("RT_Base_", "RT_PatrolRoute_", "POI_BrandenburgGate", "RUIN_")) or
                str(a.get_folder_path()).startswith("Mission/")):
            continue
        l = a.get_actor_location()
        if not (REGION[0] <= l.x <= REGION[1] and REGION[2] <= l.y <= REGION[3]):
            continue
        probe[lb] = [l.x, l.y, ground(l.x, l.y)]
    json.dump(probe, open(LAND_DIR + "ground_probe_original.json", "w"), indent=1)


# ---------------------------------------------------------------- 4. spawning
_MISSING = []


def load(path):
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        _MISSING.append(path)
        return None
    return unreal.load_asset(path)


def spawn(path, label, x, y, z, yaw=0.0, scale=1.0, pitch=0.0, roll=0.0):
    asset = load(path)
    if asset is None:
        return None
    a = eas().spawn_actor_from_object(asset, unreal.Vector(x, y, z), unreal.Rotator(roll, pitch, yaw))
    if a is None:
        _MISSING.append("spawn failed " + path)
        return None
    a.set_actor_label(label)
    a.set_folder_path(L.FOLDER)
    if scale != 1.0:
        sc = scale if isinstance(scale, (tuple, list)) else (scale, scale, scale)
        a.set_actor_scale3d(unreal.Vector(*sc))
    return a


def no_nav(a):
    for c in a.get_components_by_class(unreal.PrimitiveComponent):
        c.set_editor_property("can_ever_affect_navigation", False)


def no_collision(a):
    for c in a.get_components_by_class(unreal.PrimitiveComponent):
        c.set_collision_profile_name("NoCollision")
        c.set_editor_property("can_ever_affect_navigation", False)


def set_owner(a, player=L.SOVIET):
    for c in a.get_components_by_class(unreal.RTSComponent):
        c.set_editor_property("owning_player", player)


def spawn_stumps(felled_pts, fps):
    rnd = random.Random(1201)
    n = 0
    data = json.load(open(REMOVED)) if os.path.exists(REMOVED) else {"felled": []}
    pts = [tuple(f) for f in data.get("felled", [])] or felled_pts
    for x, y, _z, yaw in sorted(pts):
        if L.paved_dist((x, y)) <= 150.0 or in_footprint(x, y, fps, 100.0):
            continue
        sc = rnd.uniform(0.75, 1.1)
        a = spawn(A["stump"], "%sStump_%03d" % (L.PFX, n), x, y, ground(x, y) - 15.0, rnd.uniform(0, 360), sc)
        if a is None:
            return n
        n += 1
    return n


def spawn_column(rep):
    sx, sy = L.STERN
    z0, z1 = ground_min(sx, sy, 1210.0)
    # the flag pole is on the mesh's local +X (gen_boulevard.py COLUMN_POLE (3.3, 0) m, top 45 m): yaw 90 turns it
    # toward the Gate (+Y)
    col = spawn(A["column"], L.PFX + "VictoryColumn", sx, sy, z0 - 20.0, 90.0)
    if col is None:
        return
    rep["column_ground"] = [round(z0), round(z1)]
    top = col.get_actor_location() + unreal.Vector(0.0, 330.0, 4440.0)
    h = spawn(A["banner_holder"], L.PFX + "Column_BannerBar", top.x, top.y + 230.0, top.z, 90.0, 0.42)
    b = spawn(A["banner"], L.PFX + "Column_Banner", top.x, top.y + 230.0, top.z - 15.0, 90.0, 0.42, 0.0, 90.0)
    for a in (h, b):
        if a:
            no_collision(a)
            attach_rider(a, col)


def attach_rider(rider, parent):
    """The column's death sinks the actor: the banner must be Movable and attached to follow it down."""
    for c in rider.get_components_by_class(unreal.SceneComponent):
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
    rider.attach_to_actor(parent, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                          unreal.AttachmentRule.KEEP_WORLD, False)


def spawn_strip(rep):
    n = 0
    for k, (x, y) in enumerate(L.lamp_points() + L.edge_lamp_points()):
        a = spawn(A["lamp"], "%sLampStump_%02d" % (L.PFX, k), x, y, ground(x, y) - 5.0, (k * 37) % 360)
        n += 1 if a else 0
    rep["lamp_stumps"] = n
    n = 0
    for k, (x, y) in enumerate(L.dash_points()):
        z = max(ground(x, y - 400), ground(x, y), ground(x, y + 400))
        a = spawn(A["dash"], "%sDash_%02d" % (L.PFX, k), x, y, z + 6.0, 90.0)
        if a:
            no_collision(a)
            a.static_mesh_component.set_editor_property("receives_decals", False)
            n += 1
    rep["dashes"] = n
    x, y = L.LANDING_T
    z = ground_min(x, y, 600.0)[1]
    a = spawn(A["landing_t"], L.PFX + "LandingT", x, y, z + 6.0, 90.0)
    if a:
        no_collision(a)
        a.static_mesh_component.set_editor_property("receives_decals", False)
    x, y = L.WINDSOCK
    spawn(A["windsock"], L.PFX + "WindSock", x, y, ground(x, y) - 10.0, 200.0)


def spawn_revetments(rep):
    rows = []
    for k, (x, y, yaw) in enumerate(L.REVETMENTS):
        a = math.radians(yaw)
        z0, z1 = ground_min(x - 250.0 * math.cos(a), y - 250.0 * math.sin(a), 900.0)
        destructible = k in L.DESTRUCTIBLE_BAYS
        rv = spawn(A["revetment_bp" if destructible else "revetment"], "%sRevetment_%d" % (L.PFX, k), x, y, z0 - 25.0,
                   yaw)
        px, py = x + L.IL2_OFFSET * math.cos(a), y + L.IL2_OFFSET * math.sin(a)
        pz = ground_min(px, py, 300.0)[0]
        il = spawn(A["il2_bp" if destructible else "il2"], "%sIl2_%d" % (L.PFX, k), px, py, pz - 3.0, yaw)
        rows.append([k, round(z0), round(z1), rv is not None, il is not None])
    rep["revetments"] = rows


def spawn_fuel(rep):
    rnd = random.Random(77)
    x0, y0 = L.FUEL_DUMP
    n = 0
    # 14 barrel stacks in two rows of 7 (each stack holds 4 drums), a drum pile and a hand-pump stack
    for row in range(2):
        for k in range(7):
            x = x0 - 120.0 + row * 240.0
            y = y0 - 450.0 + k * 150.0
            path = A["barrels"][(row * 7 + k) % 3]
            a = spawn(path, "%sFuelDump_%02d" % (L.PFX, n), x, y, ground(x, y) - 2.0, rnd.choice((0.0, 90.0, 180.0)))
            n += 1 if a else 0
    a = spawn(A["drums"], L.PFX + "FuelDump_Drums", x0 + 420.0, y0 - 100.0, ground(x0 + 420.0, y0 - 100.0), 15.0)
    rep["fuel_dump"] = n + (1 if a else 0)
    x, y, yaw = L.FUEL_TRUCK
    z = ground_min(x, y, 300.0)[0]
    ch = spawn(A["zil_chassis"], L.PFX + "FuelTruck_Chassis", x, y, z, yaw)
    hu = spawn(A["zil_hull"], L.PFX + "FuelTruck_Hull", x, y, z, yaw)
    ar = math.radians(yaw)
    for k, (cx, cy) in enumerate(((-76, 99), (-76, -1), (-173, 99), (-173, -1), (-271, 99), (-271, -1))):
        wx = x + cx * math.cos(ar) - cy * math.sin(ar)
        wy = y + cx * math.sin(ar) + cy * math.cos(ar)
        spawn(A["barrel_mesh"], "%sFuelTruck_Cargo_%d" % (L.PFX, k), wx, wy, z + 142.0, yaw)
    rep["fuel_truck"] = [ch is not None, hu is not None]


def spawn_flak(rep):
    rows = []
    ring = load(A["flak_ring"])
    for k, (x, y, open_deg) in enumerate(L.FLAK):
        z0, z1 = ground_min(x, y, 450.0)
        a = spawn(A["bofors"], "%sFlak_%d" % (L.PFX, k), x, y, z0 - 5.0, open_deg)
        if a is None:
            continue
        set_owner(a)
        bmc = next(c for c in a.get_components_by_class(unreal.StaticMeshComponent)
                   if c.get_name() == "BuildingMeshComponent")
        if ring:
            # the concrete WeaponPosition pit becomes a sandbag ring (opening toward open_deg, the ring's +X)
            bmc.set_static_mesh(ring)
        rows.append([k, round(z0), round(z1), ring is not None])
    rep["flak"] = rows


def spawn_storch(rep):
    x, y, yaw = L.STORCH
    z0, z1 = ground_min(x, y, 400.0)
    a = spawn(A["storch"], L.PFX + "StorchWreck", x, y, z0 - 10.0, yaw)
    rep["storch"] = a is not None


def spawn_logrow(rep):
    rnd = random.Random(1500)
    side, y0, y1 = L.LOGROW
    x = L.AX + side * (L.HALF_CLEAR + 250.0)
    y = y0
    n = 0
    while y > y1:
        k = rnd.choice((1, 3, 4, 5, 6, 7, 9))
        xx = x + rnd.uniform(-120.0, 120.0)
        a = spawn(A["log"] % k, "%sLogRow_%02d" % (L.PFX, n), xx, y, ground(xx, y), 90.0 + rnd.uniform(-8, 8))
        n += 1 if a else 0
        y -= rnd.uniform(560.0, 820.0)
    rep["log_row"] = n


def spawn_strongpoint(rep):
    acts = by_label()
    src = next((acts[s] for s in STRONGPOINT_SOURCES if s in acts), None)
    if src is None:
        _MISSING.append("no EnemyStrongpoint to duplicate")
        return
    x, y, yaw = L.SQUAD_POST
    sp = eas().duplicate_actor(src, world(), unreal.Vector(0, 0, 0))
    sp.set_actor_location_and_rotation(unreal.Vector(x, y, ground(x, y)), unreal.Rotator(0, 0, 0), False, True)
    sp.set_actor_label(L.PFX + "Strongpoint")
    sp.set_folder_path(L.FOLDER)
    sp.tags = []
    sp.set_editor_property("strongpoint_id", "Boulevard")
    sp.set_editor_property("enemy_player", L.SOVIET)
    reinf = sp.get_editor_property("reinforcements")
    reinf.set_editor_property("spawners", [])
    sp.set_editor_property("reinforcements", reinf)
    # release stays as duplicated from RY_Strongpoint: Never (hold posts); the Python enum name clashes with the struct
    tr = sp.get_editor_property("trenches")
    tr.set_editor_property("dig_trenches", False)
    sp.set_editor_property("trenches", tr)
    mm = sp.get_editor_property("minimap")
    mm.set_editor_property("show_on_minimap", False)
    sp.set_editor_property("minimap", mm)
    unit = unreal.EnemyPlacementUnit()
    unit.set_editor_property("kind", unreal.EnemyPlacementUnitKind.SQUAD)
    unit.set_editor_property("squad_subtype", unreal.SquadSubtype.SQUAD_RUS_MOSIN)
    post = unreal.EnemyStrongpointPost()
    post.set_editor_property("post_id", "StripSquad")
    post.set_editor_property("post", unreal.Transform(unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, yaw),
                                                      unreal.Vector(1, 1, 1)))
    post.set_editor_property("unit_options", [unit])
    post.set_editor_property("dig_in", False)
    post.set_editor_property("take_nearby_cover", True)
    sp.set_editor_property("posts", [post])
    rep["strongpoint"] = {"source": src.get_actor_label(), "posts": 1}


# ---------------------------------------------------------------- entry points
def survey():
    summary, _f = clear_dress(dry=True)
    print(json.dumps(summary, indent=1))
    print(json.dumps(land(dry=True), indent=1))


def place(skip_missing=False):
    del _MISSING[:]
    rep = {"cleared_own": clear_own()}
    rep["clear"], felled = clear_dress(merge=rep["cleared_own"] > 0)
    rep["clear"].pop("labels", None)
    rep["land"] = land()
    fps = footprints()
    rep["stumps"] = spawn_stumps(felled, fps)
    spawn_column(rep)
    spawn_strip(rep)
    spawn_revetments(rep)
    spawn_fuel(rep)
    spawn_flak(rep)
    spawn_storch(rep)
    spawn_logrow(rep)
    spawn_strongpoint(rep)
    rep["missing"] = sorted(set(_MISSING))
    rep["blv_actors"] = len([a for a in all_actors() if a.get_actor_label().startswith(L.PFX)])
    print(json.dumps(rep, indent=1, default=str))
    if _MISSING and not skip_missing:
        raise RuntimeError("place(): missing assets %s" % sorted(set(_MISSING)))
    return rep
