"""Field_BerlinKanal round 5 in the editor (bku_editor_server.py throwaway editor): church + graveyard, hill, lanes,
decals, floating-object QA. Data from bku_r5_gen.py (Saved/FieldMaps/BerlinKanal/r5/BKU_r5.json).

    import bku_r5 as r5; r5.apply()      # idempotent: clears its own BKU_R5_ actors first
    r5.qa()                              # map-wide floating / buried check -> r5/qa_<tag>.json
    _defer = bb.W.rebuild_nav_and_save() # then the route checks (bku_map_build.check_routes, bku_nav_check)

Re-seat is a height DELTA (new raster - the raster the landscape had before this reimport, r5/applied_height.raw,
first time terrain/pre_r5), applied to every actor and every instance, so nothing keeps its old z over the hill or the
church pad, and a rerun does not move things twice.
"""
import array
import importlib
import json
import math
import os
import shutil

import unreal

import bku_map_build as bb
import bku_polish as bp

R5 = bb.SAVED + "r5/"
PFX = "BKU_R5_"
FOLDER = bb.FOLDER + "R5/"
SKIP_LABELS = ("BKU_Landscape", "BKU_Convoy_Route", "BKU_Site_Director", "BKU_Marker", "BKU_Strength", "BKU_Canal_",
               "Boundary", "BP_MissionManager", "BP_FogOfWar", "RTS_", "RVT_", "PlayerStart", "PostProcess", "SkyLight",
               "Sun", "RecastNavMesh")
SKIP_CLASSES = ("Landscape", "LandscapeStreamingProxy", "WorldSettings", "RecastNavMesh", "NavMeshBoundsVolume",
                "PostProcessVolume", "SkyLight", "DirectionalLight", "RuntimeVirtualTextureVolume", "PlayerStart",
                "AbstractNavData", "Brush", "LevelBounds", "WorldDataLayers", "WorldPartitionMiniMap")
REPORT = []


def log(t):
    REPORT.append(str(t))
    bb.log("r5 " + str(t))


def data():
    return json.load(open(R5 + "BKU_r5.json"))


class Raster:
    def __init__(self, path):
        with open(path, "rb") as h:
            self.a = array.array("H", h.read())
        self.v = 883

    def z(self, x, y):
        fx = min(max((x + 44100.0) / 100.0, 0.0), self.v - 1.001)
        fy = min(max((y + 44100.0) / 100.0, 0.0), self.v - 1.001)
        i, j = int(fx), int(fy)
        tx, ty = fx - i, fy - j
        h = lambda ii, jj: (self.a[jj * self.v + ii] - 32768.0) * 100.0 / 128.0
        return (h(i, j) * (1 - tx) * (1 - ty) + h(i + 1, j) * tx * (1 - ty) + h(i, j + 1) * (1 - tx) * ty +
                h(i + 1, j + 1) * tx * ty)


def new_raster():
    return Raster(bb.L()["files"]["height"])


def skip(actor):
    lab = actor.get_actor_label()
    if lab.startswith(SKIP_LABELS):
        return True
    cls = actor.get_class().get_name()
    return cls in SKIP_CLASSES or cls.endswith("Volume")


def _itf(c, i):
    t = c.get_instance_transform(i, True)
    return t[1] if isinstance(t, tuple) else t


def hisms(actor):
    return actor.get_components_by_class(unreal.InstancedStaticMeshComponent)


# ================================================================================================= steps
def clear_own():
    n = bb.W.clear_prefix(PFX)
    log("cleared own %d" % n)


def clear_site():
    """everything standing on the church site: actors by pivot (bounds of trees/poles reach far), instances by their
    location, decals by centre; one JSON record per run (r5/removed.json)."""
    x0, x1, y0, y1 = data()["site"]
    m = 100.0
    inside = lambda x, y: x0 - m <= x <= x1 + m and y0 - m <= y <= y1 + m
    rec = {"actors": [], "instances": []}
    for a in bb.W.all_actors():
        if skip(a) or a.get_actor_label().startswith(PFX):
            continue
        comps = hisms(a)
        if comps:
            for c in comps:
                drop = []
                for i in range(c.get_instance_count()):
                    t = _itf(c, i)
                    if inside(t.translation.x, t.translation.y):
                        drop.append(i)
                        rec["instances"].append([a.get_actor_label(), c.get_name(), i, [t.translation.x, t.translation.y,
                                                                                        t.translation.z]])
                if drop:
                    c.remove_instances(drop)
            continue
        loc = a.get_actor_location()
        if inside(loc.x, loc.y):
            rec["actors"].append([a.get_actor_label(), a.get_class().get_name(), [loc.x, loc.y, loc.z]])
            bb.actors_sub().destroy_actor(a)
    old = json.load(open(R5 + "removed.json")) if os.path.exists(R5 + "removed.json") else []
    old.append(rec)
    json.dump(old, open(R5 + "removed.json", "w"), indent=1)
    log("site cleared: actors %d, instances %d" % (len(rec["actors"]), len(rec["instances"])))


def terrain():
    bb.W.HEIGHTS = None
    ok = bb.step_reimport_terrain(heights=True)
    log("terrain reimport %s" % ok)
    return ok


def reseat(skip_comps=()):
    """actors: absolute, from the pre-round dump (dump_pre.json) -> idempotent. Instances: by delta new-old;
    skip_comps = (actor label, component name) pairs already moved by an interrupted run."""
    old_path = R5 + "applied_height.raw"
    first = not os.path.exists(old_path)
    if first:
        old_path = bb.SAVED + "terrain/pre_r5/BKU_height.raw"
    pre = Raster(bb.SAVED + "terrain/pre_r5/BKU_height.raw")
    old, new = Raster(old_path), new_raster()
    dump = {e["label"]: e for e in json.load(open(R5 + "dump_pre.json"))}
    moved = inst = 0
    for a in bb.W.all_actors():
        lab = a.get_actor_label()
        if skip(a) or lab.startswith(PFX):
            continue
        comps = hisms(a)
        if comps:
            for c in comps:
                if (lab, c.get_name()) in skip_comps:
                    continue
                n = c.get_instance_count()
                for i in range(n):
                    t = _itf(c, i)
                    d = new.z(t.translation.x, t.translation.y) - old.z(t.translation.x, t.translation.y)
                    if abs(d) > 1.0:
                        t.translation = unreal.Vector(t.translation.x, t.translation.y, t.translation.z + d)
                        c.update_instance_transform(i, t, True, i == n - 1, True)
                        inst += 1
            continue
        loc = a.get_actor_location()
        e = dump.get(lab)
        if e is None:
            continue
        x, y, z0 = e["loc"]
        if abs(loc.x - x) > 5 or abs(loc.y - y) > 5:
            continue          # moved by hand/push since the dump: leave
        z = z0 + new.z(x, y) - pre.z(x, y)
        if abs(z - loc.z) > 1.0:
            a.set_actor_location(unreal.Vector(loc.x, loc.y, z), False, True)
            moved += 1
    shutil.copy2(bb.L()["files"]["height"], R5 + "applied_height.raw")
    log("reseat: actors %d, instances %d (old raster %s)" % (moved, inst, os.path.basename(old_path)))


def first_hism():
    for a in bb.W.all_actors():
        if skip(a) or a.get_actor_label().startswith(PFX):
            continue
        comps = hisms(a)
        if comps:
            return (a.get_actor_label(), comps[0].get_name())


def finish(skip_comps=()):
    del REPORT[:]
    importlib.reload(bp)
    reseat(skip_comps)
    push_clear()
    place_actors()
    separate_trees()
    place_decals()
    place_lanes()
    return "\n".join(REPORT)


def _dist_line(x, y, pts):
    return bb.W.dist_polyline(x, y, pts)


NO_PUSH = ("Line_Heap", "POI_BridgeS", "POI_BridgeN", "Battery", "POI_Lock", "WreckTrain")


def restore_barricades():
    """earlier pushes moved designed barricades (line heaps, bridgehead fills, hedgehogs) off the lanes: put every
    NO_PUSH actor back on its pre-round xy (z re-seated by the terrain delta)."""
    by = bb.W.by_label()
    new = new_raster()
    pre = Raster(bb.SAVED + "terrain/pre_r5/BKU_height.raw")
    out = []
    for e in json.load(open(R5 + "dump_pre.json")):
        lab = e["label"]
        if not any(t in lab for t in NO_PUSH):
            continue
        a = by.get(lab)
        if a is None:
            continue
        x, y, z0 = e["loc"]
        loc = a.get_actor_location()
        if abs(loc.x - x) < 5 and abs(loc.y - y) < 5:
            continue
        a.set_actor_location(unreal.Vector(x, y, z0 + new.z(x, y) - pre.z(x, y)), False, True)
        a.set_actor_rotation(unreal.Rotator(*e["rot"]), True)
        out.append(lab)
    log("restored barricades %s" % out)


def push_clear():
    """move standing props (poles, trees, the burning wreck) off the new carriageways."""
    restore_barricades()
    d = data()
    lanes = {l["name"]: l for l in d["lanes"]}
    by = bb.W.by_label()
    new = new_raster()
    out = []
    special = {"BKU_Dress_Wreck_1": (16150.0, -4420.0, 18.0)}
    for e in d["push"]:
        a = by.get(e["label"])
        if a is None:
            continue
        loc = a.get_actor_location()
        z_off = loc.z - new.z(loc.x, loc.y)
        if e["label"] in special:
            x, y, yaw = special[e["label"]]
            a.set_actor_location(unreal.Vector(x, y, new.z(x, y) + z_off), False, True)
            a.set_actor_rotation(unreal.Rotator(0.0, 0.0, yaw), True)
            out.append((e["label"], "moved to", x, y))
            continue
        pts = lanes[e["lane"]]["points"]
        o, ext = a.get_actor_bounds(False)
        polluted = max(ext.x, ext.y) > 2500.0
        rad = 150.0 if polluted else math.hypot(ext.x, ext.y) * 0.75
        x, y = loc.x, loc.y
        for _ in range(80):
            dd = _dist_line(x, y, pts)
            if dd >= e["clear"] + rad:
                break
            gx = _dist_line(x + 50.0, y, pts) - dd
            gy = _dist_line(x, y + 50.0, pts) - dd
            n = math.hypot(gx, gy) or 1.0
            x += gx / n * 30.0
            y += gy / n * 30.0
        a.set_actor_location(unreal.Vector(x, y, new.z(x, y) + z_off), False, True)
        out.append((e["label"], round(math.hypot(x - loc.x, y - loc.y))))
    log("push clear %s" % out)


_MESH = {}


def _mesh(path):
    if path not in _MESH:
        _MESH[path] = unreal.load_asset(path)
    return _MESH[path]


def _scale(e, mesh):
    s = e["scale"]
    if not any(isinstance(v, str) for v in s):
        return s
    b = mesh.get_bounding_box()
    dia = max(b.max.x - b.min.x, b.max.y - b.min.y)
    hgt = b.max.z - b.min.z
    out = []
    for v in s:
        if isinstance(v, str) and v.startswith("XY"):
            out.append(float(v[2:]) / dia)
        elif isinstance(v, str) and v.startswith("Z"):
            out.append(float(v[1:]) / hgt)
        else:
            out.append(float(v))
    return out


def place_actors():
    d = data()
    new = new_raster()
    classes, n, missing = {}, 0, set()
    for e in d["actors"]:
        if "bp" in e:
            path = e["bp"]
            if path not in classes:
                classes[path] = unreal.EditorAssetLibrary.load_blueprint_class(path) \
                    if unreal.EditorAssetLibrary.does_asset_exist(path) else None
            if classes[path] is None:
                missing.add(path)
                continue
            z = e["z"]           # generator z: same raster file, ground + dz
            a = bb.actors_sub().spawn_actor_from_class(classes[path], unreal.Vector(e["x"], e["y"], z),
                                                       unreal.Rotator(e["roll"], e["pitch"], e["yaw"]))
            a.set_actor_scale3d(unreal.Vector(*e["scale"]))
        else:
            mesh = _mesh(e["mesh"])
            if mesh is None:
                missing.add(e["mesh"])
                continue
            sc = _scale(e, mesh)
            z = e["z"]
            if e.get("seat") == "base":
                z = _base_z(new, e, mesh, sc)
            a = bb.actors_sub().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(e["x"], e["y"], z),
                                                       unreal.Rotator(e["roll"], e["pitch"], e["yaw"]))
            c = a.static_mesh_component
            c.set_static_mesh(mesh)
            c.set_mobility(unreal.ComponentMobility.STATIC)
            a.set_actor_scale3d(unreal.Vector(*sc))
            if not e.get("collision", True):
                c.set_collision_profile_name("NoCollision")
                c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            c.set_editor_property("can_ever_affect_navigation", bool(e.get("nav", True) and e.get("collision", True)))
        if e.get("mat") or e.get("cpd"):
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                for slot, mpath in (e.get("mat") or []):
                    c.set_material(slot, unreal.load_asset(mpath))
                if e.get("cpd"):
                    c.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*e["cpd"]))
        a.set_actor_label(PFX + e["label"])
        a.set_folder_path(FOLDER + e["folder"])
        n += 1
    log("actors placed %d, missing %s" % (n, sorted(missing)))


def _base_z(new, e, mesh, sc):
    """mesh seated on the LOWEST ground under its rotated footprint (2 cm sunk): the 8 corners of its own bounding
    box (no billboard) through the actor rotation and scale, so leaning and toppled pieces sit on their side."""
    b = mesh.get_bounding_box()
    rot = unreal.Rotator(e.get("roll", 0.0), e.get("pitch", 0.0), e["yaw"])
    tf = unreal.Transform(unreal.Vector(0.0, 0.0, 0.0), rot, unreal.Vector(*sc))
    corners = [tf.transform_location(unreal.Vector(cx, cy, cz)) for cx in (b.min.x, b.max.x)
               for cy in (b.min.y, b.max.y) for cz in (b.min.z, b.max.z)]
    low = min(c.z for c in corners)
    pts = [(e["x"] + c.x, e["y"] + c.y) for c in corners] + [(e["x"], e["y"])]
    g = min(new.z(x, y) for x, y in pts)
    return g - low - 2.0


def place_decals():
    d = data()
    mats, n = {}, 0
    new = new_raster()
    for i, e in enumerate(d["decals"]):
        e = dict(e)
        e["z"] = new.z(e["x"], e["y"])
        if bp._decal(e, PFX, i, mats):
            n += 1
    for a in bb.W.all_actors():
        lab = a.get_actor_label()
        if lab.startswith(PFX + "Decal_"):
            a.set_folder_path(FOLDER + "Decals/" + lab.split("_")[3])
    log("decals placed %d of %d" % (n, len(d["decals"])))


def place_lanes():
    d = data()
    new = new_raster()
    out = []
    for ln in d["lanes"]:
        cls = unreal.EditorAssetLibrary.load_blueprint_class(ln["bp"])
        p0 = ln["points"][0]
        a = bb.actors_sub().spawn_actor_from_class(cls, unreal.Vector(p0[0], p0[1], new.z(*p0) + 100.0))
        a.set_actor_label(PFX + "Lane_" + ln["name"])
        a.set_folder_path(FOLDER + "Lanes")
        a.tags = [unreal.Name("PCG_NoStonesPath")]
        spline = a.get_component_by_class(unreal.SplineComponent)
        spline.set_spline_points([unreal.Vector(x, y, new.z(x, y) + 120.0) for x, y in ln["points"]],
                                 unreal.SplineCoordinateSpace.WORLD, True)
        spline.set_editor_property("spline_has_been_edited", True)
        a.set_editor_property("GroundOffset", ln["offset"])
        a.set_editor_property("PathWidth", ln["width"] + 1.0)
        a.set_editor_property("PathWidth", ln["width"])
        out.append((ln["name"], len(a.get_components_by_class(unreal.SplineMeshComponent))))
    log("lanes %s" % out)


# ================================================================================================= QA
QA_SKIP = ("BKU_Canal_", "BKU_R5_Lane_", "BKU_Rails", "BKU_P4_FX", "BKU_Radio")


def _comp_bounds(c):
    o, ext, _ = unreal.SystemLibrary.get_component_bounds(c)
    return o, ext


def qa(tag="qa", fix=False):
    """floating / buried check against the NEW landscape raster.
    - meshes (StaticMeshComponents of every placed actor, billboards excluded): bottom of the component box vs the
      ground at 9 points of its footprint: FLOAT if bottom > highest ground + 12 cm, HOVER if bottom > lowest ground +
      45 cm (one side lifted on a slope; skirted ruins and plateaus excepted when < 80 cm), BURIED if top < ground.
    - instances (feet skirts, backdrop ruins): pivot vs ground +-25 cm.
    - decals: ground inside the projection box.
    fix=True drops FLOAT actors by their gap + 3 cm (pivot-seated props only, never ruins)."""
    new = new_raster()
    rows = {"float": [], "hover": [], "buried": [], "inst": [], "decal": []}
    for a in bb.W.all_actors():
        lab = a.get_actor_label()
        if skip(a) or lab.startswith(QA_SKIP):
            continue
        if isinstance(a, unreal.DecalActor):
            loc = a.get_actor_location()
            depth = a.decal.get_editor_property("decal_size").x
            g = new.z(loc.x, loc.y)
            if abs(loc.z - g) > depth * 0.85:
                rows["decal"].append([lab, round(loc.z - g)])
            continue
        comps = hisms(a)
        if comps:
            for c in comps:
                mesh = c.static_mesh
                if mesh is None:
                    continue
                bmin = mesh.get_bounding_box().min.z
                for i in range(c.get_instance_count()):
                    t = _itf(c, i)
                    g = new.z(t.translation.x, t.translation.y)
                    bottom = t.translation.z + bmin * t.scale3d.z
                    if bottom - g > 25.0 or g - t.translation.z > 160.0:
                        rows["inst"].append([lab, i, round(t.translation.x), round(t.translation.y), round(bottom - g)])
            continue
        lowest_gap, worst = None, None
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            if c.static_mesh is None or not c.is_visible() or c.get_owner() != a:
                continue
            o, ext = _comp_bounds(c)
            if ext.z < 3.0:
                continue
            gs = [new.z(o.x + fx * ext.x * 0.8, o.y + fy * ext.y * 0.8) for fx in (-1, 0, 1) for fy in (-1, 0, 1)]
            bottom, top = o.z - ext.z, o.z + ext.z
            gap_hi = bottom - max(gs)
            gap_lo = bottom - min(gs)
            if lowest_gap is None or gap_lo < lowest_gap:
                lowest_gap, worst = gap_lo, (gap_hi, gap_lo, top - max(gs), c.get_name())
        if worst is None:
            continue
        gap_hi, gap_lo, top_gap, cname = worst
        loc = a.get_actor_location()
        row = [lab, round(loc.x), round(loc.y), round(gap_hi), round(gap_lo), cname]
        if gap_hi > 12.0:
            rows["float"].append(row)
            if fix and not lab.startswith("BKU_Ruin_"):
                a.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z - gap_hi - 3.0), False, True)
        elif gap_lo > 45.0 and not (lab.startswith(("BKU_Ruin_", "BKU_Foot")) and gap_lo < 80.0):
            rows["hover"].append(row)
        elif top_gap < 0.0:
            rows["buried"].append(row)
    summary = {k: len(v) for k, v in rows.items()}
    json.dump({"summary": summary, "rows": rows}, open(R5 + "qa_%s.json" % tag, "w"), indent=1)
    log("qa %s %s" % (tag, summary))
    return summary


def rail_ramp():
    """rail pieces 28-32 (28 flat; pivot at the piece's west-bound start, 9.8 m long) pitched down the embankment ramp of
    bku_r5_gen.rail_ramp. Absolute z/pitch, so re-runnable. Pivot = ground - 35 cm, as on the flat pieces."""
    R = data()["rail_ramp"]
    (p0x, p0y), (ux, uy), L, H = R["p0"], R["dir"], R["len"], R["h"]
    S0 = R.get("s0", 0.0)
    slope = math.degrees(math.atan2(H, L))
    a = [a for a in bb.W.all_actors() if a.get_actor_label() == "BKU_Rails"][0]
    done = []
    for c in hisms(a):
        n = c.get_instance_count()
        for i in range(n):
            t = _itf(c, i)
            x, y = t.translation.x, t.translation.y
            sx = (x - p0x) * ux + (y - p0y) * uy
            dy = abs(-(x - p0x) * uy + (y - p0y) * ux)
            if -50.0 < sx < L - 100.0 and dy < 200.0:
                r = t.rotation.rotator()
                K = R["knots"]

                def prof(q):                                  # piecewise linear, as the ground (bku_r5_gen)
                    if q <= K[0][0]:
                        return K[0][1]
                    for (a0, b0), (a1, b1) in zip(K[:-1], K[1:]):
                        if q <= a1:
                            return b0 + (b1 - b0) * (q - a0) / (a1 - a0)
                    return K[-1][1]
                z0, z1 = prof(sx), prof(sx + 980.0)          # chord of the smooth curve over this 9.8 m piece
                t.translation = unreal.Vector(x, y, z0 - 35.0)
                t.rotation = unreal.Rotator(roll=0.0, pitch=-math.degrees(math.atan2(z0 - z1, 980.0)), yaw=r.yaw).quaternion()
                c.update_instance_transform(i, t, True, True, True)
                done.append((i, round(x), round(t.translation.z)))
    log("rail ramp: %s, pitch -%.1f" % (done, slope))


RAIL_HEAD = 59.0 - 35.0          # rail head over the ground on a flat piece (mesh top +59, pivot = ground - 35)


def rail_crossings():
    """a lane ribbon floats GroundOffset cm over the ground; where that is above the rail head (setts, 26 cm) it hid
    the rails at the level crossing (critique f5). Lift each flat rail piece a lane crosses so its head stands 5 cm
    proud of the ribbon. Absolute (new raster), so re-runnable; ramp pieces (pitched) are left alone."""
    new = new_raster()
    lanes = [(l["points"], l.get("offset", 20.0), l["name"]) for l in data()["lanes"]]
    a = [a for a in bb.W.all_actors() if a.get_actor_label() == "BKU_Rails"][0]

    def cross(p1, p2, q1, q2):
        def o(a_, b_, c_):
            return (b_[0] - a_[0]) * (c_[1] - a_[1]) - (b_[1] - a_[1]) * (c_[0] - a_[0])
        return o(p1, p2, q1) * o(p1, p2, q2) < 0 and o(q1, q2, p1) * o(q1, q2, p2) < 0

    done = []
    for c in hisms(a):
        for i in range(c.get_instance_count()):
            t = _itf(c, i)
            r = t.rotation.rotator()
            if abs(r.pitch) > 0.05:
                continue
            x, y = t.translation.x, t.translation.y
            ux, uy = math.cos(math.radians(r.yaw)), math.sin(math.radians(r.yaw))
            # the lane is up to 7 m wide: test the piece extended by 4 m each way against the lane centreline
            p1, p2 = (x - 400.0 * ux, y - 400.0 * uy), (x + 1400.0 * ux, y + 1400.0 * uy)
            lift = 0.0
            for pts, off, nm in lanes:
                if any(cross(p1, p2, q1, q2) for q1, q2 in zip(pts[:-1], pts[1:])):
                    lift = max(lift, off + 5.0 - RAIL_HEAD)
            if lift > 0.0:
                t.translation = unreal.Vector(x, y, new.z(x, y) - 35.0 + lift)
                c.update_instance_transform(i, t, True, True, True)
                done.append((i, round(lift)))
    log("rail crossings: %s" % done)


PALE_DECALS = ("11_SettsTornUp", "12_PavingSlabs", "04_PlasterDust", "02_MasonryStrip", "14_SandstoneBlocks",
               "10_GlassShards", "06_RoofTiles", "07_SlateShards", "Concrete_Debris", "Crack", "Manhole")


def clear_lane_decals():
    """older (pre-round-5) decals of pale paving / plaster / cracks lying on the new lanes project onto the lane
    ribbons as pale polygons (critique r5-2/3): remove those within the lane width; recorded in removed.json."""
    lanes = [(l["points"], l["width"] / 2.0) for l in data()["lanes"]]

    def dline(p, pts):
        best = 1e18
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            ex, ey = bx - ax, by - ay
            t = max(0.0, min(1.0, ((p[0] - ax) * ex + (p[1] - ay) * ey) / max(ex * ex + ey * ey, 1e-9)))
            best = min(best, math.hypot(p[0] - ax - t * ex, p[1] - ay - t * ey))
        return best

    rec = {"decals_on_lanes": []}
    for a in bb.W.all_actors():
        if a.get_class().get_name() != "DecalActor" or a.get_actor_label().startswith(PFX):
            continue
        m = a.decal.get_decal_material()
        name = m.get_name() if m else ""
        if not any(k in name for k in PALE_DECALS):
            continue
        loc = a.get_actor_location()
        p = (loc.x, loc.y)
        if any(dline(p, pts) < half + 150.0 for pts, half in lanes):
            rec["decals_on_lanes"].append([a.get_actor_label(), name, [loc.x, loc.y, loc.z]])
            bb.actors_sub().destroy_actor(a)
    old = json.load(open(R5 + "removed.json")) if os.path.exists(R5 + "removed.json") else []
    old.append(rec)
    json.dump(old, open(R5 + "removed.json", "w"), indent=1)
    log("lane decals cleared: %d" % len(rec["decals_on_lanes"]))


def separate_trees():
    """trees pushed off a lane must not land in a neighbour's crown (dead-tree crowns are ~5 m across): each pushed
    tree takes the spot nearest its original (pre-round) position that keeps every lane clear and stands >= 8 m
    from every other tree. Absolute from dump_pre.json, so re-runnable."""
    d = data()
    dump = {e["label"]: e for e in json.load(open(R5 + "dump_pre.json"))}
    by = bb.W.by_label()
    new = new_raster()
    lanes = [(l["points"], l["width"] / 2.0) for l in d["lanes"]]
    pushed = sorted({e["label"] for e in d["push"] if "Tree" in e["label"]})
    trees = {lab: a for lab, a in by.items() if "Tree" in lab}
    boxes = []                   # buildings / heaps / props a crown must clear (5 m off their bounds)
    for lab, a in by.items():
        if "Tree" in lab or not lab.startswith(("BKU_Ruin_", "BKU_P4_", "BKU_Dress_", PFX)) or "Lane_" in lab:
            continue
        o, ext = a.get_actor_bounds(False)
        if max(ext.x, ext.y) > 2500.0:
            continue
        boxes.append((o.x - ext.x, o.x + ext.x, o.y - ext.y, o.y + ext.y))
    out = []
    for lab in pushed:
        a = by.get(lab)
        e = dump.get(lab)
        if a is None or e is None:
            continue
        x0, y0, z0 = e["loc"]
        z_off = z0 - Raster(bb.SAVED + "terrain/pre_r5/BKU_height.raw").z(x0, y0)
        others = [(t.get_actor_location().x, t.get_actor_location().y) for k, t in trees.items() if k != lab]
        best = None
        for r in range(0, 3001, 100):
            for k in range(max(1, r // 50)):
                ang = 2.0 * math.pi * k / max(1, r // 50)
                x, y = x0 + math.cos(ang) * r, y0 + math.sin(ang) * r
                if any(_dist_line(x, y, pts) < half + 90.0 + 150.0 for pts, half in lanes):
                    continue
                if any(math.hypot(x - ox, y - oy) < 800.0 for ox, oy in others):
                    continue
                if any(math.hypot(max(b0 - x, 0.0, x - b1), max(c0 - y, 0.0, y - c1)) < 500.0 for b0, b1, c0, c1 in boxes):
                    continue
                best = (x, y)
                break
            if best:
                break
        if best is None:
            continue
        x, y = best
        a.set_actor_location(unreal.Vector(x, y, new.z(x, y) + z_off), False, True)
        out.append((lab, round(math.hypot(x - x0, y - y0))))
    log("trees separated %s" % out)


# ================================================================================================= all
def apply():
    del REPORT[:]
    importlib.reload(bp)
    clear_own()
    clear_site()
    terrain()
    reseat()
    rail_ramp()
    push_clear()
    place_actors()
    separate_trees()
    place_decals()
    place_lanes()
    clear_lane_decals()
    rail_crossings()
    return "\n".join(REPORT)


# ================================================================================================= shots
# (name, target xy, yaw, dist, pitch): P1_y90 / C_y0 = the two user pictures (locate set, same poses)
VIEWS = [
    ("P1_y90", (17400.0, -9400.0), 90.0, 14000.0, 50.0),
    ("C_y0", (28000.0, 1000.0), 0.0, 14000.0, 50.0),
    ("church", (15400.0, -10200.0), 60.0, 6500.0, 45.0),
    ("graveyard", (13900.0, -9200.0), 120.0, 5500.0, 50.0),
    ("tower_door", (15420.0, -12000.0), 20.0, 4500.0, 35.0),
    ("hill_s", (27050.0, -2550.0), 0.0, 7500.0, 40.0),
    ("hill_w", (27050.0, -2550.0), 90.0, 7500.0, 35.0),
    ("hill_ne", (27050.0, -2550.0), 225.0, 7000.0, 45.0),
    ("lane_kirch", (17340.0, -14000.0), 90.0, 6000.0, 50.0),
    ("lane_siden", (24400.0, -9000.0), 160.0, 6000.0, 50.0),
    ("lane_sides", (-13000.0, -7000.0), 30.0, 6500.0, 50.0),
    ("lane_sides3", (-15200.0, 9500.0), 300.0, 6500.0, 50.0),
    ("lane_quayn", (7000.0, -21500.0), 120.0, 6000.0, 50.0),
    ("lane_siden_link", (12000.0, 9900.0), 200.0, 7000.0, 55.0),
    ("hill_trail", (27700.0, -2000.0), 300.0, 5000.0, 55.0),
]
SHOT_DIR = R5 + "shots/"


def cap(tag, names=None, extra=None, size=None, game=False, arm=None):
    """scene captures (EXR, tonemapped offline by bku_tonemap)."""
    import bku_shots as sh
    folder = SHOT_DIR + tag + "/"
    os.makedirs(folder, exist_ok=True)
    out = []
    for name, t, yaw, dist, pitch in (extra or VIEWS):
        if names and name not in names:
            continue
        if game:
            out.append(sh._rts(folder, "g_" + name, t, yaw, arm or sh.GAME_ARM, pitch=sh.GAME_PITCH, size=size or (1600, 900),
                               fov=sh.GAME_FOV))
            continue
        out.append(sh._rts(folder, name, t, yaw, dist, pitch=pitch, size=size or ((1400, 900) if name[:2] in ("P1", "C_")
                           else (1280, 800)), fov=50.0))
    return out


def hrs(tag, names=None, wait_ticks=120, game=True, extra=None, arm=None):
    """viewport renderer (real shadows) through a CameraActor; game=True = gameplay camera (50 m arm, pitch 65,
    fov 60) on the same targets, saved g_<name>.png. Deferred: _defer = r5.hrs(tag)."""
    import bku_shots as sh
    folder = SHOT_DIR + tag + "/"
    os.makedirs(folder, exist_ok=True)
    plan = [v for v in VIEWS if not names or v[0] in names] if not extra else list(extra)
    st = {"i": 0, "wait": 0, "cam": None}

    def tick():
        st["wait"] += 1
        if st["wait"] < wait_ticks:
            return False
        st["wait"] = 0
        if st["cam"] is not None:
            bb.actors_sub().destroy_actor(st["cam"])
            st["cam"] = None
        if st["i"] >= len(plan):
            log("hrs %s done %d" % (tag, len(plan)))
            return True
        name, (tx, ty), yaw, dist, pitch = plan[st["i"]]
        st["i"] += 1
        fov = 50.0
        if game:
            dist, pitch, fov = arm or sh.GAME_ARM, sh.GAME_PITCH, sh.GAME_FOV
        tz = bb.gz(tx, ty)
        ex = tx - math.cos(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
        ey = ty - math.sin(math.radians(yaw)) * math.cos(math.radians(pitch)) * dist
        ez = tz + math.sin(math.radians(pitch)) * dist
        cam = bb.actors_sub().spawn_actor_from_class(unreal.CameraActor, unreal.Vector(ex, ey, ez),
                                                     unreal.Rotator(0.0, -pitch, yaw))
        cc = cam.camera_component
        cc.set_editor_property("constrain_aspect_ratio", False)
        cc.set_field_of_view(fov)
        st["cam"] = cam
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, folder + ("g_" if game else "h_") + name + ".png", cam)
        return False

    return tick


# ================================================================================================= mesh-exact QA
def _mesh_verts(mesh):
    out = []
    for s in range(mesh.get_num_sections(0)):
        r = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, s)
        out += list(r[0])
    return out


def qa_mesh(labels, cell=100.0, lo=20.0, hi=160.0, min_cells=3):
    """real vertex footprint: per 1 m cell, the lowest vertex vs the landscape. A cell 'hovers' when its lowest vertex
    sits lo..hi cm above ground (overhangs: upper floors, beams, are above hi). Returns {label: (cells, worst gap,
    hover cells [(x, y, gap)])}; actors with fewer than min_cells hovering cells are dropped."""
    new = new_raster()
    by = bb.W.by_label()
    cache, res = {}, {}
    for lab in labels:
        a = by.get(lab)
        if a is None:
            continue
        cells = {}
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.static_mesh
            if m is None or not c.is_visible() or isinstance(c, unreal.InstancedStaticMeshComponent):
                continue
            key = m.get_path_name()
            if key not in cache:
                cache[key] = _mesh_verts(m)
            tf = c.get_world_transform()
            for v in cache[key]:
                w = tf.transform_location(v)
                k = (int(math.floor(w.x / cell)), int(math.floor(w.y / cell)))
                if k not in cells or w.z < cells[k]:
                    cells[k] = w.z
        hov = []
        for (i, j), z in cells.items():
            if all(n in cells for n in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1))):
                continue        # interior cell: open-bottom heaps and raised floors read as gaps there; only the rim shows
            x, y = (i + 0.5) * cell, (j + 0.5) * cell
            g = new.z(x, y)
            if lo < z - g < hi:
                hov.append((round(x), round(y), round(z - g)))
        if len(hov) >= min_cells:
            res[lab] = (len(cells), max(h[2] for h in hov), sorted(hov, key=lambda h: -h[2])[:12])
    return res


def qa_rims(tag, prefixes=("BKU_",), skip_pfx=("BKU_Ruin_", "BKU_Canal", "BKU_Rails"), cell=100.0):
    """map-wide, every non-ruin actor: rim cells of its real vertex footprint vs the landscape.
    lift = median rim gap (whole prop lifted), side = 80th percentile (one side lifted on a slope)."""
    new = new_raster()
    cache, rows = {}, []
    for a in bb.W.all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(prefixes) or lab.startswith(skip_pfx) or skip(a) or isinstance(a, unreal.DecalActor):
            continue
        cells = {}
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.static_mesh
            if m is None or not c.is_visible() or isinstance(c, (unreal.InstancedStaticMeshComponent,
                                                                  unreal.SplineMeshComponent)):
                continue
            key = m.get_path_name()
            if key not in cache:
                try:
                    cache[key] = _mesh_verts(m)
                except Exception:
                    cache[key] = []
            tf = c.get_world_transform()
            for v in cache[key][::max(1, len(cache[key]) // 6000)]:
                w = tf.transform_location(v)
                k = (int(math.floor(w.x / cell)), int(math.floor(w.y / cell)))
                if k not in cells or w.z < cells[k]:
                    cells[k] = w.z
        if not cells:
            continue
        gaps = []
        for (i, j), z in cells.items():
            if len(cells) > 4 and all(n in cells for n in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1))):
                continue
            gaps.append(z - new.z((i + 0.5) * cell, (j + 0.5) * cell))
        gaps.sort()
        lift = gaps[len(gaps) // 2]
        side = gaps[int(len(gaps) * 0.8)]
        if lift > 12.0 or side > 40.0:
            loc = a.get_actor_location()
            rows.append([lab, round(loc.x), round(loc.y), round(lift), round(side), round(gaps[0]), len(gaps)])
    rows.sort(key=lambda r: -r[4])
    json.dump(rows, open(R5 + "qa_rims_%s.json" % tag, "w"), indent=1)
    log("qa rims %s: %d" % (tag, len(rows)))
    return rows


RIM_SINK = ("BKU_P4_POI_Hill_Heap_",)       # heaps on the Truemmerberg crest overhang its edge: sink them part-way


def fix_rims(rows):
    """rows from qa_rims: lowest rim cell > 12 cm up = the whole prop is lifted -> drop it onto the ground (trains on
    rails excepted); crest heaps sink by 45% of their 80th-percentile rim gap."""
    by = bb.W.by_label()
    done = []
    for lab, x, y, lift, side, lowest, n in rows:
        a = by.get(lab)
        if a is None or "YardTrain" in lab:
            continue
        dz = 0.0
        if lowest > 12.0:
            dz = lowest - 3.0
        elif lab.startswith(RIM_SINK) and side > 60.0:
            dz = 0.45 * side
        if dz:
            loc = a.get_actor_location()
            a.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z - dz), False, True)
            done.append((lab, round(dz)))
    log("fix rims %s" % done)
    return done


def qa_final(tag, fix=False):
    """the two checks must agree before anything is moved: the box test (bottom above the HIGHEST ground under it)
    and the full-vertex rim test (lowest rim cell > 12 cm up). Rails trains excepted (wheels on rails)."""
    box = qa(tag + "_box")
    rows = json.load(open(R5 + "qa_%s_box.json" % tag))["rows"]
    cand = [r[0] for r in rows["float"]]
    by = bb.W.by_label()
    new = new_raster()
    out = []
    for lab in cand:
        a = by.get(lab)
        if a is None or "YardTrain" in lab or "TowerShaftFill" in lab:
            continue
        cells = {}
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.static_mesh
            if m is None or not c.is_visible() or isinstance(c, (unreal.InstancedStaticMeshComponent,
                                                                  unreal.SplineMeshComponent)):
                continue
            tf = c.get_world_transform()
            for v in _mesh_verts(m):
                w = tf.transform_location(v)
                k = (int(math.floor(w.x / 50.0)), int(math.floor(w.y / 50.0)))
                if k not in cells or w.z < cells[k]:
                    cells[k] = w.z
        if not cells:
            continue
        lowest = min(z - new.z((i + 0.5) * 50.0, (j + 0.5) * 50.0) for (i, j), z in cells.items())
        if lowest > 12.0:
            out.append((lab, round(lowest)))
            if fix:
                l = a.get_actor_location()
                a.set_actor_location(unreal.Vector(l.x, l.y, l.z - lowest + 3.0), False, True)
    log("qa final %s: box %s, confirmed floating %s%s" % (tag, box, out, " (dropped)" if fix else ""))
    return out
