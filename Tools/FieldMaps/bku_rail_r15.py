"""Field_BerlinKanal round 15 (2026-12-09): two switches joining both freight-yard sidings to the main line on the
town side, and proper level crossings where SideS (setts), SideN2 and QuayN (sand tracks) cross the freight line.

    import bku_rail_r15 as r15; r15.run()            # throwaway -nullrhi editor, Field_BerlinKanal loaded

Geometry: bku_rail_yard.py (offline: ladder solve, bed profile, lane extensions -> rail/yard_r15.json,
rail/crossings_r15.json); meshes: bku_rail_meshes.py (Blender, from SM_RTS_Railway_Track_01's parts).
Steps (each re-runnable):
  import_meshes   FBX -> /Game/RTS_Survival/Meshes/Civilian/Rails/Field_BerlinKanal/ (+ the sign's texture/material)
  terrain         the new tracks' bed (fill, a little cut) -> BKU_height.raw, reimported; actors re-seated by the delta
  sidings         siding panels of BKU_Rails rebuilt from the new siding lines (1: from the branch end, longer;
                  2: from the lead end, 19 m shorter); layout + protect_extra updated
  throat          BKU_R15_YardThroat (NoCollision; the terrain carries nav)
  train           the parked train's cars set onto siding 1's line
  clear           movable props on the new tracks pushed clear
  crossings       lanes extended over the rails (BKU_r5.json), respawned, r5.rail_crossings() lift, timber decks and
                  Andreaskreuz signs placed
"""
import json
import math
import os

import unreal

import bku_map_build as bb
import bku_r5 as r5
import bku_r6 as r6
import bku_rail_yard as ry

PFX = "BKU_R15_"
FOLDER = bb.FOLDER + "R15/"
DIR = "/Game/RTS_Survival/Meshes/Civilian/Rails/Field_BerlinKanal"
MESHES = ry.RAIL + "meshes/"
TRACK = "/Game/RTS_Survival/Meshes/Civilian/Rails/SM_RTS_Railway_Track_01"


def log(t):
    unreal.log("[r15] " + t)
    print("[r15] " + t)


def _import(fbx, name):
    t = unreal.AssetImportTask()
    t.filename = fbx
    t.destination_path = DIR
    t.destination_name = name
    t.replace_existing = True
    t.automated = True
    t.save = False
    opt = unreal.FbxImportUI()
    opt.import_mesh = True
    opt.import_materials = False
    opt.import_textures = False
    opt.import_as_skeletal = False
    opt.static_mesh_import_data.combine_meshes = True
    opt.static_mesh_import_data.auto_generate_collision = False
    opt.static_mesh_import_data.generate_lightmap_u_vs = True
    opt.static_mesh_import_data.remove_degenerates = True
    t.options = opt
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    return unreal.load_asset(DIR + "/" + name)


def sign_material():
    tex_t = unreal.AssetImportTask()
    tex_t.filename = MESHES + "T_BKU_Andreaskreuz.png"
    tex_t.destination_path = DIR
    tex_t.destination_name = "T_BKU_Andreaskreuz"
    tex_t.replace_existing = True
    tex_t.automated = True
    tex_t.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([tex_t])
    tex = unreal.load_asset(DIR + "/T_BKU_Andreaskreuz")
    tex.set_editor_property("filter", unreal.TextureFilter.TF_BILINEAR)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    unreal.EditorAssetLibrary.save_loaded_asset(tex, False)
    path = DIR + "/M_BKU_Andreaskreuz"
    mat = unreal.load_asset(path)
    if mat is None:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_BKU_Andreaskreuz", DIR, unreal.Material,
                                                                       unreal.MaterialFactoryNew())
    mel = unreal.MaterialEditingLibrary
    mel.delete_all_material_expressions(mat)
    ts = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -400, 0)
    ts.set_editor_property("texture", tex)
    mel.connect_material_property(ts, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 250)
    rough.set_editor_property("r", 0.72)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat, False)
    return mat


def import_meshes():
    track = unreal.load_asset(TRACK)
    mats = [s.material_interface for s in track.get_editor_property("static_materials")]
    out = {}
    names = ["SM_BKU_YardThroat"] + ["SM_BKU_Crossing_" + c["lane"] for c in json.load(open(ry.CROSS_FILE))["crossings"]]
    for n in names:
        m = _import(MESHES + n + ".fbx", n)
        sm = m.get_editor_property("static_materials")
        for i in range(len(sm)):
            m.set_material(i, mats[min(i, len(mats) - 1)])
        unreal.EditorAssetLibrary.save_loaded_asset(m, False)
        b = m.get_bounding_box()
        out[n] = (len(sm), [round(v) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)])
    ak = _import(MESHES + "SM_BKU_Andreaskreuz.fbx", "SM_BKU_Andreaskreuz")
    ak.set_material(0, sign_material())
    unreal.EditorAssetLibrary.save_loaded_asset(ak, False)
    b = ak.get_bounding_box()
    out["SM_BKU_Andreaskreuz"] = [round(v) for v in (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z)]
    log("meshes %s" % out)
    return out


# ------------------------------------------------------------------------------------------------------- terrain
def terrain():
    """the editor has no numpy: `python bku_rail_yard.py terrain` writes BKU_height.raw (+ protect_extra.json) first;
    this reimports it and re-seats every actor by the height change."""
    ok = r6.apply_terrain("r15")
    log("terrain reimport %s" % ok)
    return ok


# ------------------------------------------------------------------------------------------------------- sidings
def sidings():
    yard = json.load(open(ry.YARD_FILE))
    lay_f = ry.SAVED + "terrain/BKU_layout.json"
    lay = json.load(open(lay_f))
    old = lay.get("sidings_pre_r15") or lay["sidings"]
    lay["sidings_pre_r15"] = old
    rails = [a for a in r6.all_actors() if a.get_actor_label() == "BKU_Rails"][0]
    comp = r5.hisms(rails)[0]
    gone = []
    for i in range(comp.get_instance_count() - 1, -1, -1):
        t = r5._itf(comp, i)
        x, y = t.translation.x, t.translation.y
        if any(r5._dist_line(x, y, line) < 400.0 for line in old + yard["sidings"]) and t.translation.z < 100.0:
            gone.append(i)
    # a main-line panel never lies within 4 m of a siding line in the yard (they are 22 m apart); z < 1 m as well
    for i in gone:
        comp.remove_instance(i)
    mesh = comp.static_mesh
    box = mesh.get_bounding_box()
    size = (box.max.x - box.min.x, box.max.y - box.min.y)
    centre = ((box.max.x + box.min.x) / 2.0, (box.max.y + box.min.y) / 2.0)
    lim = bb.L()["landscape"]["size_x"] / 2.0 - 300.0
    tfs = []
    for line in yard["sidings"]:
        bb._rail_panels([tuple(p) for p in line], max(size), size[0] >= size[1], centre, lim, tfs)
    comp.add_instances(tfs, False, True)
    lay["sidings"] = yard["sidings"]
    json.dump(lay, open(lay_f, "w"), indent=1)
    log("sidings: removed %d panels, added %d" % (len(gone), len(tfs)))
    return len(gone), len(tfs)


# --------------------------------------------------------------------------------------------- throat, signs, decks
def mesh_actor(name, mesh_path, x, y, z, yaw=0.0):
    for a in r6.all_actors():
        if a.get_actor_label() == name:
            bb.actors_sub().destroy_actor(a)
    a = r6.spawn(unreal.StaticMeshActor, name, FOLDER, x, y, z, yaw)
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.STATIC)
    c.set_static_mesh(unreal.load_asset(mesh_path))
    c.set_collision_profile_name("NoCollision")
    c.set_editor_property("can_ever_affect_navigation", False)
    return a


def throat():
    y = json.load(open(ry.YARD_FILE))
    a = mesh_actor(PFX + "YardThroat", DIR + "/SM_BKU_YardThroat", y["T1"][0], y["T1"][1], 0.0)
    log("throat at %s" % (y["T1"],))
    return a


def train():
    """the parked cars onto siding 1 (its west part runs 3 deg off the cars' old common line)."""
    y = json.load(open(ry.YARD_FILE))
    line = [tuple(p) for p in y["sidings"][0]]
    new = r5.new_raster()
    moved = []
    for a in r6.all_actors():
        lab = a.get_actor_label()
        if not lab.startswith("BKU_P4_POI_YardTrain_"):
            continue
        l = a.get_actor_location()
        best = None
        for (ax, ay), (bx, by) in zip(line[:-1], line[1:]):
            ex, ey = bx - ax, by - ay
            L2 = ex * ex + ey * ey
            t = max(0.0, min(1.0, ((l.x - ax) * ex + (l.y - ay) * ey) / L2))
            px, py = ax + t * ex, ay + t * ey
            d = math.hypot(l.x - px, l.y - py)
            if best is None or d < best[0]:
                best = (d, px, py, math.degrees(math.atan2(-ey, -ex)))
        d, px, py, yaw = best
        r = math.radians(yaw)
        # rails' centre: 12 cm to the left of the layout line looking east = to the right looking west (yaw)
        cx, cy = px + ry.RAIL_N * math.sin(r), py - ry.RAIL_N * math.cos(r)
        dz = l.z - new.z(l.x, l.y)
        a.set_actor_location(unreal.Vector(cx, cy, new.z(cx, cy) + dz), False, True)
        rot = a.get_actor_rotation()
        a.set_actor_rotation(unreal.Rotator(rot.roll, rot.pitch, yaw + (180.0 if abs(((rot.yaw - yaw + 180) % 360) - 180) > 90 else 0.0)), True)
        moved.append((lab[-1], round(d), round(yaw, 1)))
    log("train cars: %s" % moved)
    return moved


CLEAR_SKIP = ("BKU_Rails", "BKU_R15_", "BKU_P4_POI_YardTrain", "BKU_Landscape", "BKU_Site_Director", "BKU_R5_Lane_")


def clear(half=520.0, apply=True):
    """props within `half` of a new track centre (lead / branch / the siding-1 extension) are pushed out sideways."""
    y = json.load(open(ry.YARD_FILE))
    lines = [[p[:2] for p in y["lead"]], [p[:2] for p in y["branch"]], [y["sidings"][0][0], y["sidings"][0][1]]]
    new = r5.new_raster()
    moved = []
    plan = []                                   # (actor, push vector)
    for a in r6.all_actors():
        lab = a.get_actor_label()
        if lab.startswith(CLEAR_SKIP) or r6.skip(a):
            continue
        l = a.get_actor_location()
        if not (12000 < l.x < 30000 and -30000 < l.y < -24000):
            continue
        o, e = a.get_actor_bounds(False)
        if max(e.x, e.y) > 3000:
            continue
        r = max(e.x, e.y) if a.get_class().get_name() != "DecalActor" else 0.0
        for line in lines:
            best = None
            for (ax, ay), (bx, by) in zip(line[:-1], line[1:]):
                ex, ey = bx - ax, by - ay
                t = max(0.0, min(1.0, ((o.x - ax) * ex + (o.y - ay) * ey) / max(ex * ex + ey * ey, 1e-9)))
                px, py = ax + t * ex, ay + t * ey
                d = math.hypot(o.x - px, o.y - py)
                if best is None or d < best[0]:
                    best = (d, px, py, ex, ey)
            d, px, py, ex, ey = best
            if d < half + r:
                n = math.hypot(ex, ey)
                nx, ny = -ey / n, ex / n
                if (o.x - px) * nx + (o.y - py) * ny < 0:
                    nx, ny = -nx, -ny
                push = half + r + 150.0 - d
                plan.append([a, nx * push, ny * push])
                break
    # actors standing on the same spot (a heap and its grit decal, a tree and its nav blockers) move as one: the
    # largest push of the group
    groups = {}
    for a in r6.all_actors():
        if a.get_actor_label().startswith(CLEAR_SKIP):
            continue
        l = a.get_actor_location()
        groups.setdefault((round(l.x / 60.0), round(l.y / 60.0)), []).append(a)
    done = set()
    for a, px, py in sorted(plan, key=lambda p: -math.hypot(p[1], p[2])):
        l = a.get_actor_location()
        for b in groups.get((round(l.x / 60.0), round(l.y / 60.0)), [a]):
            if b.get_actor_label() in done:
                continue
            done.add(b.get_actor_label())
            lb = b.get_actor_location()
            if apply:
                x2, y2 = lb.x + px, lb.y + py
                b.set_actor_location(unreal.Vector(x2, y2, lb.z - new.z(lb.x, lb.y) + new.z(x2, y2)), False, True)
            moved.append((b.get_actor_label(), round(math.hypot(px, py))))
    log("cleared %s" % moved)
    return moved


def crossings():
    d = r5.data()
    lanes, cx = ry.crossings(d["lanes"])
    # write the extended lanes back (BKU_r5.json is what protected(), clear_lane_decals and place_lanes read)
    path = r5.R5 + "BKU_r5.json"
    raw = json.load(open(path))
    byname = {l["name"]: l for l in lanes}
    for i, l in enumerate(raw["lanes"]):
        if l["name"] in ry.CROSS_LANES:
            raw["lanes"][i] = byname[l["name"]]
    json.dump(raw, open(path, "w"), indent=1)
    json.dump({"crossings": cx, "lanes": [byname[n] for n in ry.CROSS_LANES]}, open(ry.CROSS_FILE, "w"), indent=1)
    # respawn the three lanes (as r5.place_lanes)
    new = r5.new_raster()
    for a in r6.all_actors():
        if a.get_actor_label() in ["BKU_R5_Lane_" + n for n in ry.CROSS_LANES]:
            bb.actors_sub().destroy_actor(a)
    for n in ry.CROSS_LANES:
        ln = byname[n]
        cls = unreal.EditorAssetLibrary.load_blueprint_class(ln["bp"])
        p0 = ln["points"][0]
        # World->SpawnActor: the editor actor subsystem's spawn crashes under -nullrhi (viewport hit proxy)
        a = r6.spawn(cls, "BKU_R5_Lane_" + n, r5.FOLDER + "Lanes", p0[0], p0[1], new.z(*p0) + 100.0, 0.0)
        a.tags = [unreal.Name("PCG_NoStonesPath")]
        sp = a.get_component_by_class(unreal.SplineComponent)
        sp.set_spline_points([unreal.Vector(x, y, new.z(x, y) + 120.0) for x, y in ln["points"]],
                             unreal.SplineCoordinateSpace.WORLD, True)
        sp.set_editor_property("spline_has_been_edited", True)
        a.set_editor_property("GroundOffset", ln["offset"])
        a.set_editor_property("PathWidth", ln["width"] + 1.0)
        a.set_editor_property("PathWidth", ln["width"])
    r5.rail_crossings()
    r5.clear_lane_decals()
    # decks on the (lifted) panels, signs beside each approach
    rails = [a for a in r6.all_actors() if a.get_actor_label() == "BKU_Rails"][0]
    comp = r5.hisms(rails)[0]
    pz = [(r5._itf(comp, i).translation) for i in range(comp.get_instance_count())]
    out = []
    for c in cx:
        # the panel whose 10 m span holds the crossing point: its pivot z (pivot = west end; panels head west)
        cand = [t for t in pz if math.hypot(t.x - c["x"], t.y - c["y"]) < 1100.0]
        z = max(t.z for t in sorted(cand, key=lambda t: math.hypot(t.x - c["x"], t.y - c["y"]))[:2])
        mesh_actor(PFX + "Crossing_" + c["lane"], DIR + "/SM_BKU_Crossing_" + c["lane"], c["x"], c["y"], z)
        h = math.radians(c["lane_yaw"])
        dx, dy = math.cos(h), math.sin(h)
        rx, ry_ = math.sin(h), -math.cos(h)                    # right of the lane heading (map view)
        sa = abs(math.sin(math.radians(c["lane_yaw"] - c["rail_yaw"])))
        along = 520.0 / max(sa, 0.5)
        side = c["width"] / 2.0 + 90.0
        for k, sg in enumerate((-1, 1)):
            x = c["x"] + sg * dx * along - sg * rx * side
            y = c["y"] + sg * dy * along - sg * ry_ * side
            mesh_actor(PFX + "Andreaskreuz_%s_%d" % (c["lane"], k), DIR + "/SM_BKU_Andreaskreuz", x, y,
                       new.z(x, y) - 8.0, c["lane_yaw"] - 90.0)
        out.append((c["lane"], round(z, 1)))
    log("crossings %s" % out)
    return out


def run(meshes=True, do_terrain=True):
    if meshes:
        import_meshes()
    if do_terrain:
        terrain()
    sidings()
    throat()
    train()
    clear()
    crossings()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log("saved")


def wreck_off_lane(label="BKU_P4_POI_WreckTrain_0", lane_name="SideS", clear_cm=250.0):
    """the extended SideS road ran into the wrecked locomotive: slide it sideways off the road (perpendicular to the
    lane) until its rotated footprint keeps `clear_cm` from the road's edge, and check it stays off the rails."""
    a = [a for a in r6.all_actors() if a.get_actor_label() == label][0]
    b = a.static_mesh_component.static_mesh.get_bounding_box()
    l = a.get_actor_location()
    r = math.radians(a.get_actor_rotation().yaw)
    lane = [x for x in json.load(open(ry.CROSS_FILE))["lanes"] if x["name"] == lane_name][0]
    pts = lane["points"][-4:]
    (ax, ay), (bx, by) = pts[-3], pts[-1]
    ex, ey = bx - ax, by - ay
    n = math.hypot(ex, ey)
    nx, ny = -ey / n, ex / n
    if (l.x - ax) * nx + (l.y - ay) * ny < 0:
        nx, ny = -nx, -ny
    signed = []
    for X in (b.min.x, b.max.x):
        for Y in (b.min.y, b.max.y):
            px, py = l.x + X * math.cos(r) - Y * math.sin(r), l.y + X * math.sin(r) + Y * math.cos(r)
            signed.append((px - ax) * nx + (py - ay) * ny)
    push = max(0.0, lane["width"] / 2.0 + clear_cm - min(signed))
    new = r5.new_raster()
    x2, y2 = l.x + nx * push, l.y + ny * push
    a.set_actor_location(unreal.Vector(x2, y2, l.z - new.z(l.x, l.y) + new.z(x2, y2)), False, True)
    rail = [tuple(p) for p in bb.L()["rail_line"]]
    d_rail = min(r5._dist_line(x2 + X * math.cos(r) - Y * math.sin(r), y2 + X * math.sin(r) + Y * math.cos(r), rail)
                 for X in (b.min.x, 0.0, b.max.x) for Y in (b.min.y, b.max.y))
    log("wreck pushed %.0f cm to (%.0f, %.0f); nearest footprint corner to the rail centre %.0f cm" % (push, x2, y2, d_rail))
    return push, d_rail
