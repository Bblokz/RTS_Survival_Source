"""Ger_Berlin gardens + ruin footprint decals (owner 2026-12-10): editor side, run inside the owner's editor through the
uecp bridge:   exec(open('D:/UE5Projects/RTS_Survival/Saved/BerlinGardens/bg_live.py').read()); sample_heights()

Labels: BGD_<garden>_* (folder Berlin/Gardens/<garden>), BFD_<key>_NNNN (folder Berlin/Decals/Footprint/<key>).
Everything removed is written to removed.json (label, class, transform; instances with mesh + transform).
"""
import json
import math

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Saved/BerlinGardens/"
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin"
FOLDER = "Berlin/Gardens/"
FOOT_FOLDER = "Berlin/Decals/Footprint/"
FOOT_SRC = "/Game/RTS_Survival/Materials/Decals/Footprint/MI_RTS_FootprintDecal_"
FOOT_DIR = MAP + "/Footprint/"
FOOT_CELLS = ["A0_FoundationSlab", "B1_FloorPlanTrace", "B0_WallBaseSoot", "B3_GritApron"]
FOOT_TONE = dict(Desaturate=0.8, bed_mul=(1.15, 1.15, 1.17), piece_mul=(1.2, 1.2, 1.22))    # bku_r7.make_foot_mis


def world():
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not w.get_path_name().startswith(MAP):
        raise RuntimeError("wrong map: " + w.get_path_name())
    return w


def sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def all_actors():
    return sub().get_all_level_actors()


def by_label():
    return {a.get_actor_label(): a for a in all_actors()}


def gz(x, y, w=None):
    """landscape height: trace down, stepping through anything that is not the landscape."""
    w = w or world()
    ignore = []
    for _ in range(12):
        hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 6000.0), unreal.Vector(x, y, -3000.0),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                     unreal.DrawDebugTrace.NONE, False)
        if hit is None:
            return None
        t = hit.to_tuple()
        actor = t[9]
        if actor is None:
            return None
        if actor.get_class().get_name().startswith("Landscape"):
            return t[4].z
        ignore.append(actor)
    return None


def sample_heights():
    cands = json.load(open(HERE + "cands.json"))
    w = world()
    out = {}
    for c in cands:
        out[c["host"]] = [gz(x, y, w) for x, y in c["samples"]]
    open(HERE + "heights.json", "w").write(json.dumps(out))
    print("heights for %d candidates" % len(out))


def _cls(path):
    return unreal.EditorAssetLibrary.load_blueprint_class(path)


def _spawn(cls, label, folder, x, y, z, yaw, scale=None, pitch=0.0):
    a = sub().spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(0.0, pitch, yaw))
    if a is None:
        return None
    if scale is not None:
        a.set_actor_scale3d(unreal.Vector(*scale))
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


def _record(a):
    l, r, s = a.get_actor_location(), a.get_actor_rotation(), a.get_actor_scale3d()
    e = dict(label=a.get_actor_label(), cls=a.get_class().get_path_name(), loc=[l.x, l.y, l.z],
             rot=[r.roll, r.pitch, r.yaw], scale=[s.x, s.y, s.z], folder=str(a.get_folder_path()))
    if isinstance(a, unreal.DecalActor):
        m = a.decal.get_decal_material()
        ds = a.decal.get_editor_property("decal_size")
        c = a.decal.get_editor_property("decal_color")
        e.update(mat=m.get_path_name() if m else None, size=[ds.x, ds.y, ds.z], color=[c.r, c.g, c.b, c.a],
                 sort=a.decal.get_editor_property("sort_order"))
    else:
        comps = a.get_components_by_class(unreal.StaticMeshComponent)
        if comps:
            try:
                e["cpd"] = list(comps[0].get_editor_property("custom_primitive_data_defaults").get_editor_property("data"))
            except Exception:
                pass
    return e


def clear(prefix):
    n = 0
    for a in all_actors():
        if a.get_actor_label().startswith(prefix):
            sub().destroy_actor(a)
            n += 1
    return n


def _load_removed():
    try:
        return json.load(open(HERE + "removed.json"))
    except Exception:
        return {"actors": [], "instances": []}


def apply_gardens(ids=None, remove=True):
    plan = json.load(open(HERE + "plan.json"))
    w = world()
    removed = _load_removed()
    labs = by_label()
    rep = {}
    bench_cache = {}
    with unreal.ScopedEditorTransaction("Berlin gardens"):
        for g in plan["gardens"]:
            gid = g["id"]
            if ids and gid not in ids:
                continue
            pre = "BGD_%s_" % gid
            n = dict(old=clear(pre), rm=0, rm_missing=[], inst=0, inst_missing=0, walls=0, fences=0, props=0, decals=0, noz=0)
            folder = FOLDER + gid
            if remove:
                for lab in g["remove_actors"]:
                    a = labs.get(lab)
                    if a is None:
                        n["rm_missing"].append(lab)
                        continue
                    removed["actors"].append(dict(_record(a), garden=gid))
                    sub().destroy_actor(a)
                    labs.pop(lab, None)
                    n["rm"] += 1
                for it in g["remove_instances"]:
                    a = labs.get(it["label"])
                    done = False
                    if a is not None:
                        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                            if c.get_name() != it["comp"]:
                                continue
                            for i in range(c.get_instance_count()):
                                t = c.get_instance_transform(i, True)
                                if abs(t.translation.x - it["x"]) < 5.0 and abs(t.translation.y - it["y"]) < 5.0:
                                    rr = t.rotation.rotator()
                                    sm = c.get_editor_property("static_mesh")
                                    removed["instances"].append(dict(
                                        garden=gid, label=it["label"], comp=it["comp"], mesh=sm.get_path_name() if sm else None,
                                        loc=[t.translation.x, t.translation.y, t.translation.z],
                                        rot=[rr.roll, rr.pitch, rr.yaw], scale=[t.scale3d.x, t.scale3d.y, t.scale3d.z]))
                                    c.remove_instance(i)
                                    done = True
                                    break
                            break
                    n["inst" if done else "inst_missing"] += 1
            for k, p in enumerate(g["pieces"]):
                z = gz(p["x"], p["y"], w)
                if z is None:
                    n["noz"] += 1
                    continue
                a = _spawn(_cls(p["bp"]), "%sWall_%s_%03d" % (pre, p["bp"].rsplit("_BerlinGarden_", 1)[1], k), folder,
                           p["x"], p["y"], z, p["yaw"])
                if a is None:
                    continue
                for comp in a.get_components_by_class(unreal.StaticMeshComponent):
                    comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*p["cpd"]))
                n["walls"] += 1
            fence_cls = _cls("/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/BP_DestSpline_FarmFence")
            for k, pts in enumerate(g["fences"]):
                zs = [gz(x, y, w) for x, y in pts]
                if any(z is None for z in zs):
                    n["noz"] += 1
                    continue
                a = _spawn(fence_cls, "%sFence_%02d" % (pre, k), folder, pts[0][0], pts[0][1], zs[0], 0.0)
                if a is None:
                    continue
                spline = a.get_component_by_class(unreal.SplineComponent)
                spline.clear_spline_points(False)
                for (x, y), z in zip(pts, zs):
                    spline.add_spline_point(unreal.Vector(x - pts[0][0], y - pts[0][1], z - zs[0]),
                                            unreal.SplineCoordinateSpace.LOCAL, False)
                for i in range(len(pts)):
                    spline.set_spline_point_type(i, unreal.SplinePointType.LINEAR, False)
                spline.set_closed_loop(False, False)
                spline.update_spline()
                spline.set_editor_property("spline_has_been_edited", True)
                try:
                    a.set_editor_property("piece_health", a.get_editor_property("piece_health"))    # reruns construction
                except Exception:
                    a.rerun_construction_scripts()
                n["fences"] += 1
            for k, p in enumerate(g["props"]):
                z = gz(p["x"], p["y"], w)
                if z is None:
                    n["noz"] += 1
                    continue
                if p["kind"] == "tree":
                    _spawn(_cls(p["bp"]), "%sTree_%02d" % (pre, k), folder, p["x"], p["y"], z + p.get("dz", 0.0), p["yaw"],
                           (p["s"],) * 3)
                else:
                    mesh = bench_cache.get(p["mesh"]) or bench_cache.setdefault(p["mesh"], unreal.load_asset(p["mesh"]))
                    lift = -mesh.get_bounding_box().min.z if p.get("pitch", 0.0) == 0.0 else 28.0
                    a = _spawn(unreal.StaticMeshActor, "%sBench_%02d" % (pre, k), folder, p["x"], p["y"], z + lift, p["yaw"],
                               None, p.get("pitch", 0.0))
                    c = a.static_mesh_component
                    c.set_static_mesh(mesh)
                    a.set_actor_enable_collision(False)
                    c.set_editor_property("can_ever_affect_navigation", False)
                n["props"] += 1
            for k, e in enumerate(g["decals"]):
                z = gz(e["x"], e["y"], w)
                if z is None:
                    continue
                a = _spawn(unreal.DecalActor, "%sDecal_%02d" % (pre, k), folder, e["x"], e["y"], z + 20.0, e["yaw"])
                a.set_actor_rotation(unreal.Rotator(0.0, -90.0, e["yaw"]), True)
                a.decal.set_decal_material(unreal.load_asset(e["mat"]))
                a.decal.set_editor_property("decal_size", unreal.Vector(120.0, e["half"], e["half"]))
                a.decal.set_editor_property("sort_order", e["sort"])
                a.decal.set_fade_screen_size(0.003)
                n["decals"] += 1
            rep[gid] = n
    open(HERE + "removed.json", "w").write(json.dumps(removed, indent=0))
    open(HERE + "apply_report.json", "w").write(json.dumps(rep, indent=1))
    print(json.dumps(rep))


# ================================================================================================ footprint decals
def make_foot_mis():
    """map-local copies of the shared footprint decal MIs (rule: per-map assets in the folder named like the map),
    toned to the Berlin rubble ground with Field_BerlinKanal's values."""
    mel = unreal.MaterialEditingLibrary
    made = []
    for cell in FOOT_CELLS:
        dst = FOOT_DIR + "MI_BER_Foot_" + cell
        if unreal.EditorAssetLibrary.does_asset_exist(dst):
            mi = unreal.load_asset(dst)
        else:
            mi = unreal.EditorAssetLibrary.duplicate_asset(FOOT_SRC + cell, dst)
        if mi is None:
            raise RuntimeError("could not make " + dst)
        names = [str(n) for n in mel.get_scalar_parameter_names(mi)]
        if "Desaturate" in names:
            mel.set_material_instance_scalar_parameter_value(mi, "Desaturate", FOOT_TONE["Desaturate"])
        for pname, mul in (("BedTint", FOOT_TONE["bed_mul"]), ("PieceTint", FOOT_TONE["piece_mul"])):
            mel.set_material_instance_vector_parameter_value(mi, pname, unreal.LinearColor(mul[0], mul[1], mul[2], 1.0))
        unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
        made.append(dst)
    print("foot MIs: %s" % made)


def apply_foot_decals(only=None):
    """bku_r7.place_decals: rotation (0, -90, yaw), DecalSize (relief half + 80, sv / 2, su / 2),
    DecalColor (1, g, mirror ? 0 : 1, a)."""
    plan = json.load(open(HERE + "plan.json"))
    w = world()
    mats, n, noz = {}, 0, 0
    with unreal.ScopedEditorTransaction("Berlin footprint decals"):
        old = clear("BFD_")
        for k, e in enumerate(plan["foot_decals"]):
            if only and e["ruin"] not in only:
                continue
            m = mats.get(e["mat"]) or mats.setdefault(e["mat"], unreal.load_asset(e["mat"]))
            if m is None:
                raise RuntimeError("missing " + e["mat"])
            ya = math.radians(e["yaw"])
            ru, rv = math.cos(ya), math.sin(ya)
            du, dv = -rv, ru
            zs = [gz(e["x"] + ru * e["su"] * fu + du * e["sv"] * fv, e["y"] + rv * e["su"] * fu + dv * e["sv"] * fv, w)
                  for fu in (-0.5, 0.0, 0.5) for fv in (-0.5, 0.0, 0.5)]
            zs = [z for z in zs if z is not None]
            if not zs:
                noz += 1
                continue
            zc = (max(zs) + min(zs)) / 2.0
            depth = (max(zs) - min(zs)) / 2.0 + 80.0
            a = _spawn(unreal.DecalActor, "BFD_%s_%04d" % (e["key"], k), FOOT_FOLDER + e["key"], e["x"], e["y"], zc, e["yaw"])
            a.set_actor_rotation(unreal.Rotator(0.0, -90.0, e["yaw"]), True)
            comp = a.decal
            comp.set_decal_material(m)
            comp.set_editor_property("decal_size", unreal.Vector(depth, e["sv"] / 2.0, e["su"] / 2.0))
            comp.set_editor_property("sort_order", e["sort"])
            comp.set_editor_property("decal_color", unreal.LinearColor(1.0, e["g"], 0.0 if e["mirror"] else 1.0, e["a"]))
            comp.set_fade_screen_size(0.002)
            n += 1
    print("foot decals: removed %d, placed %d, no ground %d" % (old, n, noz))


def look_at(x, y, dist=4200.0, yaw=90.0, pitch=-55.0):
    """editor viewport to an RTS-like view of (x, y); the game camera looks north on this map family (toward -y?):
    yaw is given by the caller."""
    z = gz(x, y) or 0.0
    cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    loc = unreal.Vector(x - cy * cp * dist, y - sy * cp * dist, z - sp * dist)
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(loc, unreal.Rotator(0.0, pitch, yaw))
