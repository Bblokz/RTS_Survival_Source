"""Field_BerlinKanal rounds 6-13 (owner goal 2026-12-08: floating ruins, Berlin row-house blocks with walled gardens,
one more high area, POIs such as a radio tower in place of small ruin clusters; 8 improvement rounds).

Runs in a -nullrhi throwaway editor (bku_editor_nullrhi.sh + bku_editor_server.py, client bku_cmd.py), never the
owner's editor. Under -nullrhi the editor's spawn_actor_from_class crashes (viewport placement), so every actor is
spawned with MissionMapTestLibrary.map_test_spawn_actor (World->SpawnActor) and then teleported to its exact spot.

    import bku_r6 as r6; r6.dump("pre_r6")        # every actor -> r6/dump_<tag>.json (offline planning input)
    r6.qa_ruins("r6_0")                           # vertex-footprint float check of every ruin / dress actor
    r6.apply(n)                                   # round n data from bku_r6_gen.py (r6/BKU_r6_<n>.json)
"""
import array
import json
import math
import os

import unreal

import bku_map_build as bb

R6 = bb.SAVED + "r6/"
os.makedirs(R6, exist_ok=True)
PFX = "BKU_R6_"
FOLDER = bb.FOLDER + "R6/"
REPORT = []


def log(t):
    REPORT.append(str(t))
    bb.log("r6 " + str(t))


def world():
    return unreal.EditorLevelLibrary.get_editor_world()


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


class Raster:
    """the landscape heights as last imported (BKU_height.raw, 883 x 883, 1 m)."""

    def __init__(self, path=None):
        path = path or bb.L()["files"]["height"]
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


def all_actors():
    return unreal.EditorLevelLibrary.get_all_level_actors()


def by_label():
    return {a.get_actor_label(): a for a in all_actors()}


def _itf(c, i):
    t = c.get_instance_transform(i, True)
    return t[1] if isinstance(t, tuple) else t


_VERTS = {}


def mesh_verts(mesh):
    key = mesh.get_path_name()
    if key not in _VERTS:
        out = []
        try:
            for s in range(mesh.get_num_sections(0)):
                r = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, s)
                out += [(v.x, v.y, v.z) for v in r[0]]
        except Exception:
            out = []
        _VERTS[key] = out
    return _VERTS[key]


# ================================================================================================= dump
def dump(tag):
    rows = []
    for a in all_actors():
        lab = a.get_actor_label()
        cls = a.get_class().get_name()
        loc, rot, sc = a.get_actor_location(), a.get_actor_rotation(), a.get_actor_scale3d()
        e = {"label": lab, "class": cls, "loc": [round(loc.x, 1), round(loc.y, 1), round(loc.z, 1)],
             "rot": [round(rot.roll, 2), round(rot.pitch, 2), round(rot.yaw, 2)],
             "scale": [round(sc.x, 3), round(sc.y, 3), round(sc.z, 3)], "folder": str(a.get_folder_path())}
        ism = a.get_components_by_class(unreal.InstancedStaticMeshComponent)
        if ism:
            e["inst"] = []
            for c in ism:
                m = c.static_mesh
                items = []
                for i in range(c.get_instance_count()):
                    t = _itf(c, i)
                    r = t.rotation.rotator()
                    items.append([round(t.translation.x, 1), round(t.translation.y, 1), round(t.translation.z, 1),
                                  round(r.yaw, 2), round(t.scale3d.x, 3)])
                e["inst"].append({"comp": c.get_name(), "mesh": m.get_path_name() if m else None, "items": items})
        else:
            meshes = []
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                if c.static_mesh is None:
                    continue
                o, ext, _ = unreal.SystemLibrary.get_component_bounds(c)
                meshes.append({"comp": c.get_name(), "mesh": c.static_mesh.get_path_name(), "vis": c.is_visible(),
                               "o": [round(o.x), round(o.y), round(o.z)], "ext": [round(ext.x), round(ext.y), round(ext.z)]})
            if meshes:
                e["meshes"] = meshes
            if isinstance(a, unreal.DecalActor):
                d = a.decal
                m = d.get_decal_material()
                e["decal"] = {"mat": m.get_path_name() if m else None,
                              "size": [round(v) for v in (d.decal_size.x, d.decal_size.y, d.decal_size.z)]}
        rows.append(e)
    json.dump(rows, open(R6 + "dump_%s.json" % tag, "w"))
    log("dump %s: %d actors" % (tag, len(rows)))
    return len(rows)


# ================================================================================================= float QA
def footprint_gaps(a, ground, cell=50.0):
    """rim cells of the actor's real vertex footprint (visible static meshes, no instances / splines): per cell the
    lowest vertex minus the landscape. Returns sorted gaps (rim cells only) and the cell dict."""
    cells = {}
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        m = c.static_mesh
        if m is None or not c.is_visible() or isinstance(c, (unreal.InstancedStaticMeshComponent,
                                                              unreal.SplineMeshComponent)):
            continue
        tf = c.get_world_transform()
        vs = mesh_verts(m)
        for v in vs[::max(1, len(vs) // 20000)]:
            w = tf.transform_location(unreal.Vector(*v))
            k = (int(math.floor(w.x / cell)), int(math.floor(w.y / cell)))
            if k not in cells or w.z < cells[k]:
                cells[k] = w.z
    gaps = []
    for (i, j), z in cells.items():
        if len(cells) > 6 and all(n in cells for n in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1))):
            continue
        gaps.append(z - ground.z((i + 0.5) * cell, (j + 0.5) * cell))
    gaps.sort()
    return gaps, cells


def qa_ruins(tag, prefixes=("BKU_",), skip_pfx=("BKU_Canal", "BKU_Rails", "BKU_Landscape", "BKU_Convoy",
                                                     "BKU_Site", "BKU_Marker", "BKU_Strength", "BKU_R5_Lane")):
    """every BKU_ actor with a static mesh: rim-cell gaps. lowest > 8 cm = the whole piece floats; p25 > 20 cm = a
    quarter of its rim hangs in the air (one end lifted, or a slab bridging a dip)."""
    ground = Raster()
    rows = []
    for a in all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(prefixes) or lab.startswith(skip_pfx) or isinstance(a, unreal.DecalActor):
            continue
        gaps, cells = footprint_gaps(a, ground)
        if len(gaps) < 3:
            continue
        lowest, p25, med = gaps[0], gaps[len(gaps) // 4], gaps[len(gaps) // 2]
        if lowest > 8.0 or p25 > 20.0:
            loc = a.get_actor_location()
            rows.append([lab, round(loc.x), round(loc.y), round(lowest), round(p25), round(med), round(gaps[-1]),
                         len(gaps)])
    rows.sort(key=lambda r: -r[4])
    json.dump(rows, open(R6 + "qa_%s.json" % tag, "w"), indent=1)
    kinds = {}
    for r in rows:
        k = r[0].split("_")[1] if r[0].count("_") > 1 else r[0]
        kinds[k] = kinds.get(k, 0) + 1
    log("qa_ruins %s: %d flagged %s" % (tag, len(rows), kinds))
    return rows


def qa_stats(tag, prefix="BKU_Ruin_"):
    """per ruin piece type: rim-gap stats of every actor (no threshold) + the footprint-skirt instances (pivot and
    vertex rim vs ground). -> r6/stats_<tag>.json"""
    ground = Raster()
    per = {}
    for a in all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(prefix) or a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            continue
        gaps, _ = footprint_gaps(a, ground)
        if len(gaps) < 3:
            continue
        piece = lab[len(prefix):].rsplit("_", 1)[0]
        loc = a.get_actor_location()
        per.setdefault(piece, []).append([lab, round(loc.x), round(loc.y), round(gaps[0]), round(gaps[len(gaps) // 4]),
                                          round(gaps[len(gaps) // 2]), round(gaps[int(len(gaps) * 0.9)])])
    feet = []
    for a in all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(("BKU_Foot_", "BKU_Ruin_Backdrop")):
            continue
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            m = c.static_mesh
            if m is None:
                continue
            vs = mesh_verts(m)
            vs = vs[::max(1, len(vs) // 3000)]
            for i in range(c.get_instance_count()):
                t = _itf(c, i)
                cells = {}
                for v in vs:
                    w = t.transform_location(unreal.Vector(*v))
                    k = (int(math.floor(w.x / 50.0)), int(math.floor(w.y / 50.0)))
                    if k not in cells or w.z < cells[k]:
                        cells[k] = w.z
                gaps = sorted(z - ground.z((ii + 0.5) * 50.0, (jj + 0.5) * 50.0) for (ii, jj), z in cells.items())
                if gaps:
                    feet.append([lab, i, round(t.translation.x), round(t.translation.y),
                                 round(t.translation.z - ground.z(t.translation.x, t.translation.y)), round(gaps[0]),
                                 round(gaps[len(gaps) // 4]), round(gaps[len(gaps) // 2])])
    json.dump({"pieces": per, "feet": feet}, open(R6 + "stats_%s.json" % tag, "w"))
    log("stats %s: %d piece types, %d feet" % (tag, len(per), len(feet)))


def foot_surface(cell=50.0, prefixes=("BKU_Foot_",)):
    """cells (50 cm) -> highest vertex of any footprint-skirt instance (the skirt's top surface)."""
    top = {}
    for a in all_actors():
        if not a.get_actor_label().startswith(prefixes):
            continue
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            m = c.static_mesh
            if m is None:
                continue
            vs = mesh_verts(m)
            vs = vs[::max(1, len(vs) // 4000)]
            for i in range(c.get_instance_count()):
                t = _itf(c, i)
                for v in vs:
                    w = t.transform_location(unreal.Vector(*v))
                    k = (int(math.floor(w.x / cell)), int(math.floor(w.y / cell)))
                    if k not in top or w.z > top[k]:
                        top[k] = w.z
    return top


def qa_support(tag, prefix="BKU_Ruin_", cell=50.0):
    """each ruin's rim cells vs the support under them = max(landscape, skirt top). Floating = a rim cell more than
    15 cm over its support. Reports per ruin: share of rim cells floating, median and p90 float, and whether any skirt
    lies under it at all (orphaned ruin)."""
    ground = Raster()
    top = foot_surface(cell)
    rows = []
    for a in all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(prefix) or a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            continue
        gaps_raw, cells = footprint_gaps(a, ground, cell)
        if not cells:
            continue
        rim, covered = [], 0
        for (i, j), z in cells.items():
            if len(cells) > 6 and all(n in cells for n in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1))):
                continue
            g = ground.z((i + 0.5) * cell, (j + 0.5) * cell)
            s = top.get((i, j))
            if s is not None and s > g:
                covered += 1
                g = s
            rim.append(z - g)
        rim.sort()
        fl = [r for r in rim if r > 15.0]
        loc = a.get_actor_location()
        rows.append([lab, round(loc.x), round(loc.y), round(len(fl) / float(len(rim)), 2),
                     round(rim[len(rim) // 2]), round(rim[int(len(rim) * 0.9)]), round(covered / float(len(rim)), 2),
                     len(rim)])
    rows.sort(key=lambda r: -r[3])
    json.dump(rows, open(R6 + "support_%s.json" % tag, "w"), indent=1)
    bad = [r for r in rows if r[3] > 0.25]
    log("support %s: %d ruins, %d with >25%% of rim floating, %d with no skirt under them" %
        (tag, len(rows), len(bad), len([r for r in rows if r[6] == 0.0])))
    return rows


# ================================================================================================= CPU preview export
FBX = R6 + "fbx/"


def _export_fbx(mesh):
    """raw LOD0 geometry in UE local cm: <name>.v (float32 xyz), <name>.t (int32 tri indices), section-offset merged."""
    os.makedirs(FBX, exist_ok=True)
    name = mesh.get_name()
    if os.path.exists(FBX + name + ".t"):
        return name
    vs, ts = array.array("f"), array.array("i")
    for s in range(mesh.get_num_sections(0)):
        r = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, s)
        base = len(vs) // 3
        for v in r[0]:
            vs.extend((v.x, v.y, v.z))
        ts.extend(base + i for i in r[1])
    with open(FBX + name + ".v", "wb") as h:
        vs.tofile(h)
    with open(FBX + name + ".t", "wb") as h:
        ts.tofile(h)
    return name


def _tf_row(tf, name, lab, cpd=None):
    q = tf.rotation
    return {"mesh": name, "label": lab, "t": [tf.translation.x, tf.translation.y, tf.translation.z],
            "q": [q.x, q.y, q.z, q.w], "s": [tf.scale3d.x, tf.scale3d.y, tf.scale3d.z], "cpd": cpd}


def export_scene(tag, crop, skip=("BKU_P4_Decal", "BKU_R5_Decal", "BKU_Decal", "BKU_Canal_Water", "BKU_Landscape")):
    """every visible static mesh (actors, instances, spline meshes as their straight mesh is skipped) whose pivot lies
    in crop = (x0, x1, y0, y1) -> r6/scene_<tag>.json + one FBX per mesh in r6/fbx (cached)."""
    x0, x1, y0, y1 = crop
    inside = lambda x, y: x0 <= x <= x1 and y0 <= y <= y1
    rows = []
    for a in all_actors():
        lab = a.get_actor_label()
        if lab.startswith(skip) or isinstance(a, unreal.DecalActor):
            continue
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.static_mesh
            if m is None or not c.is_visible() or isinstance(c, unreal.SplineMeshComponent):
                continue
            if isinstance(c, unreal.InstancedStaticMeshComponent):
                for i in range(c.get_instance_count()):
                    t = _itf(c, i)
                    if inside(t.translation.x, t.translation.y):
                        rows.append(_tf_row(t, _export_fbx(m), lab))
                continue
            tf = c.get_world_transform()
            if not inside(tf.translation.x, tf.translation.y):
                continue
            cpd = None
            try:
                v = c.get_editor_property("custom_primitive_data").get_editor_property("data")
                cpd = list(v)[:4] if v else None
            except Exception:
                cpd = None
            rows.append(_tf_row(tf, _export_fbx(m), lab, cpd))
    json.dump({"crop": crop, "rows": rows}, open(R6 + "scene_%s.json" % tag, "w"))
    log("export_scene %s: %d meshes placed, %d fbx cached" % (tag, len(rows), len(os.listdir(FBX))))
    return len(rows)


# ================================================================================================= terrain apply
SKIP_LABELS = ("BKU_Landscape", "BKU_Convoy_Route", "BKU_Site_Director", "BKU_Marker", "BKU_Strength", "BKU_Canal_",
               "Boundary", "BP_MissionManager", "BP_FogOfWar", "RTS_", "RVT_", "PlayerStart", "PostProcess", "SkyLight",
               "Sun", "RecastNavMesh")
SKIP_CLASSES = ("Landscape", "LandscapeStreamingProxy", "WorldSettings", "RecastNavMesh", "NavMeshBoundsVolume",
                "PostProcessVolume", "SkyLight", "DirectionalLight", "RuntimeVirtualTextureVolume", "PlayerStart",
                "AbstractNavData", "Brush", "LevelBounds", "WorldDataLayers", "WorldPartitionMiniMap")
ANCHORED = ("BKU_Ruin_", "BKU_Foot_", "BKU_R6_Row", "BKU_R6_Foot")    # define the mounds: never moved by a reseat


def skip(a):
    lab = a.get_actor_label()
    if lab.startswith(SKIP_LABELS):
        return True
    cls = a.get_class().get_name()
    return cls in SKIP_CLASSES or cls.endswith("Volume")


def apply_terrain(tag):
    """reimport heights + layers written by bku_r6_gen.py, then move every actor / instance that is not a ruin or a
    skirt by the height change under its pivot (new raster - the raster applied before, r6/applied_height.raw)."""
    import shutil
    prev = R6 + "applied_height.raw"
    old = Raster(prev if os.path.exists(prev) else R6 + "pre_r6_height.raw")
    ok = bb.step_reimport_terrain(heights=True)
    new = Raster()
    moved = inst = 0
    for a in all_actors():
        lab = a.get_actor_label()
        if skip(a) or lab.startswith(ANCHORED):
            continue
        comps = a.get_components_by_class(unreal.InstancedStaticMeshComponent)
        if comps:
            for c in comps:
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
        d = new.z(loc.x, loc.y) - old.z(loc.x, loc.y)
        if abs(d) > 1.0:
            a.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + d), False, True)
            moved += 1
    shutil.copy2(bb.L()["files"]["height"], prev)
    log("apply_terrain %s: reimport %s, reseat actors %d, instances %d" % (tag, ok, moved, inst))
    return ok


# ================================================================================================= row houses
_CLS = {}


def bp_class(path):
    if path not in _CLS:
        _CLS[path] = unreal.EditorAssetLibrary.load_blueprint_class(path)             if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    return _CLS[path]


def spawn(cls, label, folder, x, y, z, yaw, scale=None):
    """World->SpawnActor (the -nullrhi safe path), then the exact transform."""
    a = unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), cls, unreal.Vector(x, y, z),
                                                          unreal.Rotator(0.0, 0.0, yaw))
    if a is None:
        return None
    a.set_actor_location(unreal.Vector(x, y, z), False, True)
    a.set_actor_rotation(unreal.Rotator(0.0, 0.0, yaw), True)
    if scale is not None:
        a.set_actor_scale3d(unreal.Vector(*scale))
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


def clear_prefix(prefix):
    sub = actors_sub()
    n = 0
    for a in all_actors():
        if a.get_actor_label().startswith(prefix):
            sub.destroy_actor(a)
            n += 1
    return n


def foot_actor(mesh, bucket):
    """a new skirt instance actor (BKU_R6_Foot_<mesh>_<bucket>) for a skirt mesh the original dress never used."""
    m = unreal.load_asset(bb.RUIN_KIT + "Footprints/" + mesh)
    if m is None:
        return None
    a = spawn(unreal.Actor, "%sFoot_%s_%d" % (PFX, mesh.replace("SM_BerlinFoot_", ""), bucket),
              FOLDER + "Rows/Footprints", 0.0, 0.0, 0.0, 0.0)
    if a is None:
        return None
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(a)[0]
    handle, _ = sds.add_new_subobject(unreal.AddNewSubobjectParams(
        parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent))
    c = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
    c.set_static_mesh(m)
    c.set_mobility(unreal.ComponentMobility.STATIC)
    c.set_material(0, unreal.load_asset(bb.RUIN_KIT + "Materials/MI_BerlinRuin_Rubble_Foot"))
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    c.set_editor_property("can_ever_affect_navigation", False)
    bb.set_cpd(c, bb.FOOT_TINTS[bucket])
    return a


def add_feet(tag, meshes):
    """(re)place only the skirts of the given meshes from rows_<tag>.json (after a partial apply_rows)."""
    R = json.load(open(R6 + "rows_%s.json" % tag))
    pre = Raster(R6 + "pre_r6_height.raw")
    n = 0
    for f in R["feet"]:
        if f["mesh"] not in meshes:
            continue
        lab = "%sFoot_%s_%d" % (PFX, f["mesh"].replace("SM_BerlinFoot_", ""), f["bucket"])
        a = by_label().get(lab) or foot_actor(f["mesh"], f["bucket"])
        c = a.get_component_by_class(unreal.InstancedStaticMeshComponent)
        c.add_instance(unreal.Transform(unreal.Vector(f["x"], f["y"], pre.z(f["x"], f["y"])),
                                        unreal.Rotator(0.0, 0.0, f["yaw"]), unreal.Vector(1.0, f["sy"], 1.0)), True)
        n += 1
    log("add_feet %s %s: %d" % (tag, meshes, n))
    return n


def apply_rows(tag, prev=None):
    """r6/rows_<tag>.json (bku_r6_rows.py): take out the loose ruins / heaps / trees of the rebuilt blocks and their
    skirt instances, then place the row houses (destructible ruin BPs on the pre-r6 ground, like the original dress),
    their skirts (added to the BKU_Foot_* instance actors), garden walls and garden props (on the current ground;
    apply_terrain moves them with the new mounds)."""
    R = json.load(open(R6 + "rows_%s.json" % tag))
    sub = actors_sub()
    labs = by_label()
    gone = 0
    for lab in R["remove_actors"]:
        a = labs.get(lab)
        if a is not None:
            sub.destroy_actor(a)
            gone += 1
    # skirt instances: match by xy within 5 cm, remove from the highest index down
    want = {}
    for lab, comp, x, y in R["remove_feet"]:
        want.setdefault(lab, []).append((x, y))
    if prev:
        # the skirts an earlier apply_rows added (to BKU_Foot_* or to its own BKU_R6_Foot_* actors)
        for f in json.load(open(R6 + "rows_%s.json" % prev))["feet"]:
            short = "%s_%d" % (f["mesh"].replace("SM_BerlinFoot_", ""), f["bucket"])
            for lab in ("BKU_Foot_" + short, PFX + "Foot_" + short):
                want.setdefault(lab, []).append((f["x"], f["y"]))
    feet_gone = 0
    for lab, pts in want.items():
        a = labs.get(lab)
        if a is None:
            continue
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            kill = []
            for i in range(c.get_instance_count()):
                t = _itf(c, i).translation
                if any(abs(t.x - x) < 5.0 and abs(t.y - y) < 5.0 for x, y in pts):
                    kill.append(i)
            for i in sorted(kill, reverse=True):
                c.remove_instance(i)
            feet_gone += len(kill)
    removed_rows = clear_prefix(PFX + "Row_") + clear_prefix(PFX + "Garden_") + clear_prefix(PFX + "GProp_")
    pre = Raster(R6 + "pre_r6_height.raw")
    cur = Raster()
    folder = FOLDER + "Rows/"
    placed = {"ruins": 0, "walls": 0, "props": 0, "feet": 0, "missing": set()}
    for k, e in enumerate(R["ruins"]):
        cls = bp_class(bb.RUIN_KIT + "Blueprints/BP_BerlinRuin_" + e["piece"])
        if cls is None:
            placed["missing"].add(e["piece"])
            continue
        a = spawn(cls, "%sRow_%s_%04d" % (PFX, e["piece"], k), folder + e["block"], e["x"], e["y"],
                  pre.z(e["x"], e["y"]), e["yaw"], (1.0, e["sy"], 1.0) if abs(e["sy"] - 1.0) > 0.002 else None)
        if a is None:
            continue
        comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if comp is not None:
            t = e["tint"]
            comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(t[0], t[1], t[2], e["soot"]))
        placed["ruins"] += 1
    # skirts: into the existing BKU_Foot_<mesh>_<bucket> actors (material + tint per bucket already set)
    groups = {}
    for f in R["feet"]:
        groups.setdefault((f["mesh"], f["bucket"]), []).append(f)
    labs = by_label()
    for (mesh, bucket), items in groups.items():
        short = mesh.replace("SM_BerlinFoot_", "")
        a = labs.get("BKU_Foot_%s_%d" % (short, bucket)) or labs.get("%sFoot_%s_%d" % (PFX, short, bucket))
        if a is None:
            a = next((labs.get("BKU_Foot_%s_%d" % (short, b)) for b in range(4) if labs.get("BKU_Foot_%s_%d" % (short, b))), None)
        if a is None:
            a = foot_actor(mesh, bucket)
        if a is None:
            placed["missing"].add(mesh)
            continue
        c = a.get_component_by_class(unreal.InstancedStaticMeshComponent)
        tfs = [unreal.Transform(unreal.Vector(f["x"], f["y"], pre.z(f["x"], f["y"])), unreal.Rotator(0.0, 0.0, f["yaw"]),
                                unreal.Vector(1.0, f["sy"], 1.0)) for f in items]
        c.add_instances(tfs, False, True)
        placed["feet"] += len(tfs)
    for k, w in enumerate(R["walls"]):
        cls = bp_class(bb.ENV + "Berlin/GardenWalls/BP_BerlinGarden_" + w["piece"])
        if cls is None:
            placed["missing"].add(w["piece"])
            continue
        sx = w.get("sx", 1.0)
        a = spawn(cls, "%sGarden_%s_%04d" % (PFX, w["piece"], k), folder + w["block"], w["x"], w["y"],
                  cur.z(w["x"], w["y"]), w["yaw"], (sx, 1.0, 1.0) if abs(sx - 1.0) > 0.002 else None)
        if a is None:
            continue
        for comp in a.get_components_by_class(unreal.StaticMeshComponent):
            comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*w["cpd"]))
        placed["walls"] += 1
    blocker = bp_class("/Game/RTS_Survival/Blueprints/Nav/BlockingActors/RTS_BP_NavBlocker_CharOnly")
    for k, p in enumerate(R["props"]):
        cls = bp_class(p["bp"])
        if cls is None:
            placed["missing"].add(p["bp"])
            continue
        z = cur.z(p["x"], p["y"])
        s = (p["s"], p["s"], p["s"])
        a = spawn(cls, "%sGProp_%s_%04d" % (PFX, p["kind"], k), folder + p["block"], p["x"], p["y"], z, p["yaw"], s)
        if a is not None and p["kind"] == "tree" and blocker is not None:
            spawn(blocker, "%sGProp_NavBlock_%04d" % (PFX, k), folder + p["block"], p["x"], p["y"], z, p["yaw"], s)
        placed["props"] += 1
    placed["missing"] = sorted(placed["missing"])
    log("apply_rows %s: removed actors %d, skirt instances %d, old r6 rows %d; placed %s" % (
        tag, gone, feet_gone, removed_rows, placed))
    return placed


def seat_on_slope(a, ras, x, y, yaw, r, dz=0.0):
    """tilt an actor's up axis to the ground plane fitted over a radius-r disc, and seat it at the lowest of the
    plane's rim heights so no edge of its base hangs over the slope (the rest is buried)."""
    pts = [(x + rr * math.cos(t), y + rr * math.sin(t)) for rr in (r * 0.55, r * 0.8, r)
           for t in [k * math.pi / 8 for k in range(16)]]
    zs = [ras.z(px, py) for px, py in pts]
    gx = (ras.z(x + r, y) - ras.z(x - r, y)) / (2 * r)
    gy = (ras.z(x, y + r) - ras.z(x, y - r)) / (2 * r)
    n = unreal.Vector(-gx, -gy, 1.0)
    n.normalize()
    fwd = unreal.Vector(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0.0)
    rot = unreal.MathLibrary.make_rot_from_zx(n, fwd)
    zc = ras.z(x, y)
    # plane through the centre; the rim of the base sits on the plane, the real ground under the rim is at zs:
    # sink by the largest amount the plane rides above the ground on the rim
    over = max(0.0, max((zc + gx * (px - x) + gy * (py - y)) - zz for (px, py), zz in zip(pts, zs)))
    a.set_actor_location(unreal.Vector(x, y, zc - over + dz), False, True)
    a.set_actor_rotation(rot, True)


def wall_float_qa(prefix=PFX + "Garden_", fix=False, skirt=28.0):
    """garden wall pieces run along local X (4 m, 8 m Long, 0.6 m piers): ground under the base line at 9 points vs the
    piece's base (pivot z, skirt 28 cm below). fix=True pitches the piece along the slope (keeps it upright across)
    and seats it so the whole base line is at least 5 cm in the ground."""
    ras = Raster()
    gaps, fixed = [], 0
    for a in all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(prefix):
            continue
        l = a.get_actor_location()
        r = a.get_actor_rotation()
        sx = a.get_actor_scale3d().x
        half = (400.0 if "Long" in lab else (30.0 if "Pier" in lab else 200.0)) * sx
        c, s_ = math.cos(math.radians(r.yaw)), math.sin(math.radians(r.yaw))
        ts = [-1.0 + k * 0.25 for k in range(9)]
        gs = [ras.z(l.x + c * half * t, l.y + s_ * half * t) for t in ts]
        slope = math.tan(math.radians(r.pitch))   # positive pitch raises +X in UE
        base = [l.z + slope * half * t for t in ts]
        gap = max(b - g for b, g in zip(base, gs))
        gaps.append((round(gap, 1), lab))
        if fix and gap > skirt - 5.0:
            pitch = math.degrees(math.atan2(gs[-1] - gs[0], 2.0 * half)) if half > 60.0 else 0.0
            pitch = max(-12.0, min(12.0, pitch))
            k = math.tan(math.radians(pitch))
            zc = min(g - k * half * t for g, t in zip(gs, ts)) - 5.0
            a.set_actor_location(unreal.Vector(l.x, l.y, zc), False, True)
            a.set_actor_rotation(unreal.Rotator(0.0, pitch, r.yaw), True)
            fixed += 1
    gaps.sort(reverse=True)
    n = len(gaps)
    over = sum(1 for g, _ in gaps if g > skirt)
    log("wall_float_qa %s: %d pieces, base above ground > skirt %d, worst %s, fixed %d" % (prefix, n, over, gaps[:5], fixed))
    return gaps


HEAP_R = {"Collapse_L": 700.0, "Collapse_S": 540.0, "Concrete_A": 400.0, "Concrete_B": 400.0, "Concrete_C": 400.0,
          "Brick": 340.0, "Block": 340.0}


def heap_float_qa(fix=False, tol=15.0):
    """every BP_BerlinCoverHeap_* actor: how far its (flat, as placed) skirt rim rides over the ground; fix=True tilts
    and seats the ones over tol with seat_on_slope."""
    ras = Raster()
    res, fixed = [], 0
    for a in all_actors():
        cn = a.get_class().get_name()
        if not cn.startswith("BP_BerlinCoverHeap_"):
            continue
        kind = cn[len("BP_BerlinCoverHeap_"):-2]
        r = HEAP_R.get(kind, 400.0) * a.get_actor_scale3d().x * 0.85
        l = a.get_actor_location()
        rot = a.get_actor_rotation()
        over = 0.0
        for rr in (r * 0.6, r):
            for k in range(16):
                t = k * math.pi / 8
                # the rim point on the actor's tilted base plane
                v = unreal.Vector(rr * math.cos(t), rr * math.sin(t), 0.0)
                w = unreal.MathLibrary.greater_greater_vector_rotator(v, rot)
                over = max(over, (l.z + w.z) - ras.z(l.x + w.x, l.y + w.y))
        res.append((round(over, 1), a.get_actor_label()))
        if fix and over > tol:
            seat_on_slope(a, ras, l.x, l.y, rot.yaw, r / 0.85)
            fixed += 1
    res.sort(reverse=True)
    log("heap_float_qa: %d heaps, over %g cm: %d, worst %s, fixed %d" % (len(res), tol, sum(1 for o, _ in res if o > tol),
                                                                       res[:4], fixed))
    return res


def _comp_tfs(c):
    """world transforms to place a component's mesh at: one per instance for instanced components (an HISM's own
    component transform is the actor's, usually the world origin), else the component's"""
    if isinstance(c, unreal.InstancedStaticMeshComponent):
        return [_itf(c, i) for i in range(c.get_instance_count())]
    return [c.get_world_transform()]


def base_float(prefix, band=40.0):
    """bottom vertices (lowest `band` cm of each mesh) of every static mesh of the actors whose label starts with
    prefix, in world space, against the raster: worst height above ground and the share of base vertices floating
    more than 10 cm."""
    ras = Raster()
    out = []
    for a in all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(prefix):
            continue
        worst, n, nf = -1e9, 0, 0
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            if c.static_mesh is None or not c.is_visible():
                continue
            v = mesh_verts(c.static_mesh)
            zmin = min(p[2] for p in v)
            for tf in _comp_tfs(c):
                for p in v:
                    if p[2] > zmin + band:
                        continue
                    w = unreal.MathLibrary.transform_location(tf, unreal.Vector(*p))
                    g = ras.z(w.x, w.y)
                    d = w.z - g
                    worst = max(worst, d)
                    n += 1
                    nf += d > 10.0
        out.append((lab, round(worst, 1), n, round(nf / max(n, 1), 2)))
    log("base_float %s: %s" % (prefix, out))
    return out


def under_float(prefix, labels=None):
    """true underside gap per actor from _cell_gaps (base cells only): (label, worst gap cm, cells, share > 10 cm,
    share > 25 cm)."""
    ras = Raster()
    out = []
    for a in all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(prefix) or (labels is not None and lab not in labels):
            continue
        gaps = [g for _, _, g in _cell_gaps(a, ras)]
        if not gaps:
            continue
        n = len(gaps)
        out.append((lab, round(max(gaps), 1), n, round(sum(g > 10.0 for g in gaps) / n, 2),
                    round(sum(g > 25.0 for g in gaps) / n, 2)))
    log("under_float %s: %d actors" % (prefix, len(out)))
    return out


def _cell_gaps(a, ras, cell=25.0, band=120.0, base=40.0):
    """[(x, y, gap)] per 25 cm ground cell: the actor's lowest vertex there minus the ground. Only BASE cells count: the
    cell's lowest vertex is within `base` cm of its mesh's local bottom. A cell whose lowest point is higher up in the
    mesh is the underside of an overhang (a wall cap, a breach notch, a drum hoop, a heap lip), not a base standing off
    the ground: if the base floated, its own cells would show it."""
    cells = {}
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        if c.static_mesh is None or not c.is_visible():
            continue
        v = mesh_verts(c.static_mesh)
        if not v:
            continue
        zmin = min(p[2] for p in v)
        for tf in _comp_tfs(c):
            for p in v:
                if p[2] > zmin + band:
                    continue
                w = unreal.MathLibrary.transform_location(tf, unreal.Vector(*p))
                k = (int(w.x // cell), int(w.y // cell))
                if k not in cells or w.z < cells[k][2]:
                    cells[k] = (w.x, w.y, w.z, p[2] - zmin)
    return [(x, y, z - ras.z(x, y)) for x, y, z, lz in cells.values() if lz <= base]


def _pctl(vals, q):
    v = sorted(vals)
    return v[min(len(v) - 1, int(round(q / 100.0 * (len(v) - 1))))] if v else 0.0


def fix_under(labels, q=95.0, max_sink=150.0):
    """ground the actors the underside test (under_float) flags. Broken garden walls (_B: the fallen chunk lies on the
    local +Y side) are turned 180 degrees when that puts the chunk on the uphill side; trees and props get a slope-fit
    lean (max 10 degrees); then every actor sinks until the q-th percentile of its underside cells touches the ground
    (paired tree nav blockers follow). Returns [(label, flipped, sink cm, worst gap after, share > 25 cm after)]."""
    ras = Raster()
    L = by_label()
    out = []
    for lab in labels:
        a = L.get(lab)
        if a is None:
            continue
        flipped = False
        old = a.get_actor_location()
        if "_B_" in lab and lab.startswith(PFX + "Garden_"):
            before = _pctl([g for _, _, g in _cell_gaps(a, ras)], q)
            r = a.get_actor_rotation()
            a.set_actor_rotation(unreal.Rotator(roll=r.roll, pitch=-r.pitch, yaw=r.yaw + 180.0), True)
            after = _pctl([g for _, _, g in _cell_gaps(a, ras)], q)
            if after < before - 2.0:
                flipped = True
            else:
                a.set_actor_rotation(r, True)
        elif not lab.startswith(PFX + "Garden_"):
            seat_by_verts(a, ras, tilt=True, max_tilt=10.0, pct=90.0, max_sink=max_sink)
        gaps = [g for _, _, g in _cell_gaps(a, ras)]
        sink = max(0.0, min(max_sink, _pctl(gaps, q) + 3.0))
        l = a.get_actor_location()
        if sink > 0.0:
            a.set_actor_location(unreal.Vector(l.x, l.y, l.z - sink), False, True)
        nb = L.get(lab.replace("_tree_", "_NavBlock_")) or L.get(lab + "_NavBlock")
        if nb is not None:
            nl = a.get_actor_location()
            nb.set_actor_location(unreal.Vector(nl.x, nl.y, nl.z), False, True)
        gaps = [g for _, _, g in _cell_gaps(a, ras)]
        out.append((lab, flipped, round(old.z - a.get_actor_location().z, 1), round(max(gaps), 1),
                    round(sum(g > 25.0 for g in gaps) / max(1, len(gaps)), 3)))
    log("fix_under: %s" % out)
    return out


def seat_trees_worst(prefixes=("BKU_",), scales=(0.8, 1.2), yaw_step=30.0, q=95.0, tol=3.0, max_sink=150.0, dry=False):
    """dead trees (BP_Scorch_Dest_Dead*) re-roll their mesh's yaw and scale in the construction script (unseeded), so a
    vertex seating made against one variant is wrong after the next load or the cook. Sink every tree so its root base
    is grounded for the WORST variant: every dead-tree mesh used on the map x yaw in `yaw_step` steps x the scale range.
    The actor's own tilt is kept. Paired nav blockers follow. Returns [(label, sink cm)]."""
    ras = Raster()
    trees = [a for a in all_actors() if a.get_actor_label().startswith(prefixes) and
             a.get_class().get_name().startswith("BP_Scorch_Dest_Dead") and "NavBlock" not in a.get_actor_label()]
    meshes = {}                                          # class -> {mesh name: base vertices}
    for a in trees:
        per = meshes.setdefault(a.get_class().get_name(), {})
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            if c.static_mesh is not None and c.static_mesh.get_name() not in per:
                v = mesh_verts(c.static_mesh)
                zmin = min(p[2] for p in v)
                base = sorted({(round(p[0]), round(p[1]), round(p[2])) for p in v if p[2] <= zmin + 40.0})
                per[c.static_mesh.get_name()] = base
    L = by_label()
    out = []
    for a in trees:
        comps = [c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.static_mesh is not None]
        if not comps:
            continue
        c = comps[0]
        rel = c.relative_location
        loc = a.get_actor_location()
        rot = a.get_actor_rotation()
        sa = a.get_actor_scale3d().x
        fx = unreal.MathLibrary.get_forward_vector(rot)
        rx = unreal.MathLibrary.get_right_vector(rot)
        ux = unreal.MathLibrary.get_up_vector(rot)
        need = -1e9
        for base in meshes[a.get_class().get_name()].values():
            for k in range(int(360.0 / yaw_step)):
                cy, sy = math.cos(math.radians(k * yaw_step)), math.sin(math.radians(k * yaw_step))
                for sc in scales:
                    cells = {}
                    for px, py, pz in base:
                        lx = (px * cy - py * sy) * sc + rel.x
                        ly = (px * sy + py * cy) * sc + rel.y
                        lz = pz * sc + rel.z
                        wx = loc.x + sa * (fx.x * lx + rx.x * ly + ux.x * lz)
                        wy = loc.y + sa * (fx.y * lx + rx.y * ly + ux.y * lz)
                        wz = loc.z + sa * (fx.z * lx + rx.z * ly + ux.z * lz)
                        key = (int(wx // 25.0), int(wy // 25.0))
                        if key not in cells or wz < cells[key][2]:
                            cells[key] = (wx, wy, wz)
                    gaps = [z - ras.z(x, y) for x, y, z in cells.values()]
                    need = max(need, _pctl(gaps, q) + tol)
        sink = max(0.0, min(max_sink, need))
        if sink > 0.0 and not dry:
            a.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z - sink), False, True)
            lab = a.get_actor_label()
            nb = L.get(lab.replace("_tree_", "_NavBlock_")) or L.get(lab + "_NavBlock")
            if nb is not None:
                nb.set_actor_location(a.get_actor_location(), False, True)
        out.append((a.get_actor_label(), round(sink, 1)))
    log("seat_trees_worst: %d trees, meshes %s, sunk %d, max %.0f" % (len(out), {k: list(v) for k, v in meshes.items()},
                                                                     sum(1 for o in out if o[1] > 0),
                                                                     max([o[1] for o in out] or [0])))
    return out


def seat_by_verts(a, ras=None, tilt=True, max_tilt=14.0, pct=100.0, band=40.0, tol=4.0, max_sink=160.0):
    """tilt an actor to the ground plane fitted under its mesh's bottom vertices (least squares) and lower it until the
    pct-th percentile of those vertices is `tol` cm below the ground. For props, heaps, sandbags, trees, small wrecks."""
    ras = ras or Raster()
    comps = [c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.static_mesh is not None and c.is_visible()]
    if not comps:
        return None
    l = a.get_actor_location()
    yaw = a.get_actor_rotation().yaw

    def bottoms():
        pts = []
        for c in comps:
            v = mesh_verts(c.static_mesh)
            zmin = min(p[2] for p in v)
            tf = c.get_world_transform()
            for p in v:
                if p[2] <= zmin + band:
                    w = unreal.MathLibrary.transform_location(tf, unreal.Vector(*p))
                    pts.append((w.x, w.y, w.z))
        return pts
    if tilt:
        pts = bottoms()
        # ground plane z = A + B dx + C dy around the pivot
        sx = sy = sxx = syy = sxy = sz = sxz = syz = 0.0
        n = 0
        for x, y, _ in pts[:: max(1, len(pts) // 400)]:
            dx, dy, g = x - l.x, y - l.y, ras.z(x, y)
            sx += dx; sy += dy; sxx += dx * dx; syy += dy * dy; sxy += dx * dy; sz += g; sxz += dx * g; syz += dy * g
            n += 1
        M = [[n, sx, sy], [sx, sxx, sxy], [sy, sxy, syy]]
        rhs = [sz, sxz, syz]

        def det3(m):
            return (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                    + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]))
        D = det3(M)
        if abs(D) < 1e-9:
            B = C = 0.0
        else:
            sol = []
            for col in range(3):
                Mc = [[rhs[r] if c_ == col else M[r][c_] for c_ in range(3)] for r in range(3)]
                sol.append(det3(Mc) / D)
            _, B, C = sol
        nrm = unreal.Vector(-B, -C, 1.0)
        nrm.normalize()
        ang = math.degrees(math.acos(max(-1.0, min(1.0, nrm.z))))
        if ang > max_tilt:
            k = math.tan(math.radians(max_tilt)) / max(1e-6, math.tan(math.radians(ang)))
            nrm = unreal.Vector(-B * k, -C * k, 1.0)
            nrm.normalize()
        fwd = unreal.Vector(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0.0)
        a.set_actor_rotation(unreal.MathLibrary.make_rot_from_zx(nrm, fwd), True)
    pts = bottoms()
    d = sorted(z - ras.z(x, y) for x, y, z in pts)
    q = d[min(len(d) - 1, int(len(d) * pct / 100.0))] if pct < 100.0 else d[-1]
    sink = max(-max_sink, min(max_sink, q + tol))
    if abs(sink) > 0.5:
        a.set_actor_location(unreal.Vector(l.x, l.y, l.z - sink), False, True)
    return round(sink, 1)


PROP_CLASSES = ("BP_BerlinCoverHeap_", "BP_Cover_RusSandbags_", "BP_BerlinCover_", "BP_Env_Destroyed",
                "BP_Scorch_Dest_Dead", "BP_BerlinRuin_B8_DebrisBed")


def on_mesh(a, ras):
    """True when the ground under the actor's pivot is a placed mesh (bridge deck, quay, ruin) rather than landscape."""
    l = a.get_actor_location()
    hit = unreal.SystemLibrary.line_trace_single(world(), unreal.Vector(l.x, l.y, l.z + 150.0),
                                                 unreal.Vector(l.x, l.y, l.z - 600.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [a], unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return False
    t = hit.to_tuple()
    blocking, actor = t[0], t[9]
    if not blocking or actor is None:
        return False
    if actor.get_class().get_name().startswith("Landscape"):
        return False
    return t[4].z > ras.z(l.x, l.y) + 30.0          # impact point clearly above the landscape


def seat_props(prefixes=("BKU_",), skip_words=("Bridge", "Lock", "Quay", "Weir", "Dam", "Canal"), dry=False):
    """vertex-seat every prop actor (PROP_CLASSES) of the map: heaps / sandbags / masonry / wrecks / debris beds tilt to
    the ground and sink; dead trees only sink (90th percentile). Props standing on a mesh are left alone."""
    ras = Raster()
    done, skipped = [], []
    for a in all_actors():
        lab = a.get_actor_label()
        cn = a.get_class().get_name()
        if not lab.startswith(prefixes) or not cn.startswith(PROP_CLASSES) or any(w in lab for w in skip_words):
            continue
        if "NavBlock" in lab:
            continue
        if on_mesh(a, ras):
            skipped.append(lab)
            continue
        if dry:
            done.append((lab, None))
            continue
        tree = cn.startswith("BP_Scorch_Dest_Dead")
        sink = seat_by_verts(a, ras, tilt=not tree, pct=90.0 if tree else 100.0, max_sink=320.0,
                             max_tilt=8.0 if cn.startswith(("BP_Env_Destroyed", "BP_BerlinRuin")) else 14.0)
        done.append((lab, sink))
        if tree:
            # the paired nav blocker follows its tree
            pass
    big = sorted([d for d in done if d[1] is not None], key=lambda d: -abs(d[1]))[:8]
    log("seat_props: seated %d, on a mesh (left) %d %s, biggest moves %s" % (len(done), len(skipped), skipped[:8], big))
    return done, skipped


def garden_access():
    """QA: every walled back garden (BKU_R6_GProp_* spot) must have a complete Character path to the nearest point of the
    convoy route network (road). Short queries only: long HQ queries hit the Recast A* node budget and come back partial
    even when the garden is open. Run after RebuildNavigation. Returns the sealed garden labels."""
    import bku_map_build as bbm
    import bku_nav_check as nc
    nav = nc._nav_datas()["Character"]
    ras = Raster()
    w_ = world()
    route = bbm.W.by_label()[bbm.PREFIX + "Convoy_Route"]
    o = route.get_actor_location()
    hubs = []
    for prop in ("route_points", "branch_points"):
        pts = [(o.x + q.x, o.y + q.y) for q in route.get_editor_property(prop)]
        for a_, b_ in zip(pts, pts[1:]):                  # densify to ~20 m
            n = max(1, int(math.hypot(b_[0] - a_[0], b_[1] - a_[1]) / 2000.0))
            hubs += [(a_[0] + (b_[0] - a_[0]) * k / n, a_[1] + (b_[1] - a_[1]) * k / n) for k in range(n)]

    def proj(x, y):
        r = unreal.NavigationSystemV1.project_point_to_navigation(w_, unreal.Vector(x, y, ras.z(x, y) + 50.0), nav, None,
                                                                  unreal.Vector(60.0, 60.0, 250.0))
        if r is None or math.hypot(r.x - x, r.y - y) > 90.0:
            return None
        return r
    sealed, far, ok = [], [], 0
    for g in all_actors():
        lab = g.get_actor_label()
        if not lab.startswith(PFX + "GProp_") or "NavBlock" in lab:
            continue
        l = g.get_actor_location()
        hub = sorted(hubs, key=lambda h: math.hypot(h[0] - l.x, h[1] - l.y))[:3]
        good = False
        for k in range(16):                                # 3 m ring, then 6 m (a heap covers the near ring)
            rad = 300.0 if k < 8 else 600.0
            p = proj(l.x + rad * math.cos(k * math.pi / 4), l.y + rad * math.sin(k * math.pi / 4))
            if p is None:
                continue
            for h in hub:
                q = proj(*h)
                if q is not None and nc._path(nav, p, q)[1]:
                    good = True
                    break
            if good:
                break
        if good:
            ok += 1
        else:
            sealed.append((lab, round(math.hypot(hub[0][0] - l.x, hub[0][1] - l.y) / 100.0)))
    log("garden_access: open %d, sealed %d %s" % (ok, len(sealed), sealed))
    return sealed


def place_poi_decals(tag):
    """decals of r6/poi_<tag>.json: removes the POI's own decals and, inside `clear_decals` (x0, x1, y0, y1), the house
    rubble decals of the cleared block (P4 rubble / R5 fill / craters); spawns the POI decals on the current ground."""
    import bku_polish as bpo
    P = json.load(open(R6 + "poi_%s.json" % tag))
    ras = Raster()
    sub = actors_sub()
    gone, n, mats = 0, 0, {}
    for poi in P["pois"]:
        box = poi.get("clear_decals") or []
        for a in all_actors():
            lab = a.get_actor_label()
            if lab.startswith("%sPOI_%s_Decal_" % (PFX, poi["name"])):
                sub.destroy_actor(a)
                gone += 1
            elif box and a.get_class().get_name() == "DecalActor" and                     lab.startswith(("BKU_P4_Decal_rubble_", "BKU_R5_Decal_r5fill_", "BKU_Decal_crater")):
                l = a.get_actor_location()
                if box[0] < l.x < box[1] and box[2] < l.y < box[3]:
                    sub.destroy_actor(a)
                    gone += 1
        for i, e in enumerate(poi.get("decals", [])):
            e = dict(e)
            e["z"] = ras.z(e["x"], e["y"])
            if bpo._decal(e, "%sPOI_%s_" % (PFX, poi["name"]), i, mats):
                n += 1
        for a in all_actors():
            lab = a.get_actor_label()
            if lab.startswith("%sPOI_%s_Decal_" % (PFX, poi["name"])):
                a.set_folder_path(FOLDER + "POI/" + poi["name"] + "/Decals")
    log("place_poi_decals %s: removed %d, placed %d" % (tag, gone, n))
    return gone, n


def place_dress(tag):
    """r6/dress_<tag>.json (bku_r6_dress.py): replaces every actor whose label starts with an entry's label stem."""
    items = json.load(open(R6 + "dress_%s.json" % tag))
    stems = sorted({"_".join(e["label"].split("_")[:3]) + "_" for e in items})
    removed = sum(clear_prefix(st) for st in stems)
    cur = Raster()
    blocker = bp_class("/Game/RTS_Survival/Blueprints/Nav/BlockingActors/RTS_BP_NavBlocker_CharOnly")
    placed, missing = 0, set()
    for e in items:
        cls = bp_class(e["bp"])
        if cls is None:
            missing.add(e["bp"])
            continue
        z = (e["z"] if e.get("z") is not None else cur.z(e["x"], e["y"])) + e.get("dz", 0.0)
        s = e.get("s", 1.0)
        sc = (s, s, s) if abs(s - 1.0) > 0.002 else None
        a = spawn(cls, e["label"], bb.FOLDER + e["folder"], e["x"], e["y"], z, e["yaw"], sc)
        if a is None:
            continue
        if e.get("align"):
            seat_on_slope(a, cur, e["x"], e["y"], e["yaw"], e["align"], e.get("dz", 0.0))
        if e.get("kind") == "tree" and blocker is not None:
            spawn(blocker, e["label"] + "_NavBlock", bb.FOLDER + e["folder"], e["x"], e["y"], z, e["yaw"], sc)
        placed += 1
    log("place_dress %s: removed %d, placed %d, missing %s" % (tag, removed, placed, sorted(missing)))
    return placed


def _inside(poly, x, y, grow=0.0):
    P = [tuple(p) for p in poly]
    cx = sum(p[0] for p in P) / len(P)
    cy = sum(p[1] for p in P) / len(P)
    rmin = min(math.hypot(p[0] - cx, p[1] - cy) for p in P)
    f = 1.0 + grow / max(1.0, rmin)
    Q = [(cx + (p[0] - cx) * f, cy + (p[1] - cy) * f) for p in P]
    ins = False
    for i in range(len(Q)):
        (x1, y1), (x2, y2) = Q[i], Q[(i + 1) % len(Q)]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            ins = not ins
    return ins


CLEAR_PFX = ("BKU_Ruin_", "BKU_Dress_Heap", "BKU_Dress_Cover", "BKU_Dress_Tree", "BKU_R6_Row_", "BKU_R6_Garden_",
             "BKU_R6_GProp_")


def apply_pois(tag, phase):
    """r6/poi_<tag>.json (bku_r6_poi.py). phase "remove": clears the POI blocks (ruins, heaps, dead trees and their nav
    blockers, row-house pieces, skirt instances; never Radio / P4 POI actors). phase "place": spawns the POI actors on
    the reimported terrain (pad z from r6/pads_applied.json)."""
    P = json.load(open(R6 + "poi_%s.json" % tag))
    sub = actors_sub()
    if phase == "remove":
        gone, inst, trees = 0, 0, []
        for a in all_actors():
            lab = a.get_actor_label()
            l = a.get_actor_location()
            for poi in P["pois"]:
                if lab.startswith(CLEAR_PFX) and "Backdrop" not in lab and _inside(poi["block_points"], l.x, l.y, 300.0):
                    if "Tree" in lab or "tree" in lab:
                        trees.append((l.x, l.y))
                    sub.destroy_actor(a)
                    gone += 1
                    break
        for a in all_actors():
            if a.get_class().get_name() == "RTS_BP_NavBlocker_CharOnly_C":
                l = a.get_actor_location()
                if any(math.hypot(l.x - x, l.y - y) < 300.0 for x, y in trees):
                    sub.destroy_actor(a)
                    gone += 1
        for a in all_actors():
            lab = a.get_actor_label()
            if not lab.startswith(("BKU_Foot_", PFX + "Foot_")):
                continue
            for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                kill = []
                for i in range(c.get_instance_count()):
                    t = _itf(c, i).translation
                    if any(_inside(poi["block_points"], t.x, t.y, 300.0) for poi in P["pois"]):
                        kill.append(i)
                for i in sorted(kill, reverse=True):
                    c.remove_instance(i)
                inst += len(kill)
        log("apply_pois %s remove: actors %d, skirt instances %d" % (tag, gone, inst))
        return gone, inst
    pads = json.load(open(R6 + "pads_applied.json"))
    removed = sum(clear_prefix("%sPOI_%s_" % (PFX, poi["name"])) for poi in P["pois"])
    cur = Raster()
    blocker = bp_class("/Game/RTS_Survival/Blueprints/Nav/BlockingActors/RTS_BP_NavBlocker_CharOnly")
    placed, missing = 0, set()
    for poi in P["pois"]:
        mine = [pd for pd in pads if pd["poi"] == poi["name"]]
        for e in poi["items"]:
            if e["z_mode"] == "pad":
                z = mine[e["pad"]]["z"]
            else:
                z = cur.z(e["x"], e["y"])
            z += e.get("dz", 0.0)
            s = e.get("s", 1.0)
            sc = (s, s, s) if abs(s - 1.0) > 0.002 else None
            if e.get("sy") is not None and abs(e["sy"] - 1.0) > 0.002:
                sc = (s, s * e["sy"], s)
            if e.get("mesh"):
                m = unreal.load_asset(e["mesh"])
                if m is None:
                    missing.add(e["mesh"])
                    continue
                a = spawn(unreal.StaticMeshActor, e["label"], bb.FOLDER + e["folder"], e["x"], e["y"], z, e["yaw"], sc)
                a.static_mesh_component.set_static_mesh(m)
                a.static_mesh_component.set_mobility(unreal.ComponentMobility.STATIC)
            else:
                cls = bp_class(e["bp"])
                if cls is None:
                    missing.add(e["bp"])
                    continue
                a = spawn(cls, e["label"], bb.FOLDER + e["folder"], e["x"], e["y"], z, e["yaw"], sc)
            if a is None:
                continue
            if e.get("align"):
                seat_by_verts(a, cur, tilt=True)
            elif e.get("kind") == "tree":
                seat_by_verts(a, cur, tilt=False, pct=90.0)
            if e.get("kind") == "tree" and blocker is not None:
                spawn(blocker, e["label"] + "_NavBlock", bb.FOLDER + e["folder"], e["x"], e["y"], z, e["yaw"], sc)
            placed += 1
    log("apply_pois %s place: removed %d, placed %d, missing %s" % (tag, removed, placed, sorted(missing)))
    return placed


def save():
    w = world()
    ok = unreal.EditorLoadingAndSavingUtils.save_packages([w.get_outermost()], False)   # transform-only Python edits do not always dirty the level
    log("save %s" % ok)
    return ok
