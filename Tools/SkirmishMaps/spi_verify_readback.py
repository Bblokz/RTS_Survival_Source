"""r7 verification inside the throwaway editor (spi_editor_server), on the map as saved:
- readback(): every static mesh / instance / spline-mesh piece in the r7 zones with its world transform (as built),
  lane splines, then exports each mesh used there to OBJ (for spi_verify_render.py, Blender);
- crossings(): rail head vs lane surface vs plank deck at each level crossing, from the placed actors;
- mi_check(): the map-local MI_SPI_* instances as loaded from disk vs the values spi_map_build would set (nothing saved).

    import spi_verify_readback as V; V.readback(); V.crossings(); V.mi_check()
"""
import json
import math
import os

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/r7/verify/"
ZONES = {   # x0, x1, y0, y1 (south half; the north is its 180 degree twin)
    "terraces": (-31500.0, -16000.0, 1000.0, 19000.0),
    "depot": (-23500.0, -4500.0, -29500.0, -21000.0),
    "friedhof": (-15500.0, -7500.0, -21000.0, -10800.0),
    "x_ufer": (-4200.0, 600.0, -27000.0, -21500.0),
    "x_tram": (-28500.0, -23800.0, -27200.0, -21800.0),
}


def _in(x, y, z):
    return z[0] <= x <= z[1] and z[2] <= y <= z[3]


def _zones(x, y):
    return [k for k, z in ZONES.items() if _in(x, y, z)]


def _tf(t):
    q = t.rotation
    return {"loc": [t.translation.x, t.translation.y, t.translation.z], "quat": [q.w, q.x, q.y, q.z],
            "scale": [t.scale3d.x, t.scale3d.y, t.scale3d.z]}


def _mesh_path(m):
    return m.get_path_name().split(".")[0] if m else None


def readback():
    os.makedirs(OUT + "meshes", exist_ok=True)
    items, splines, lanes, meshes = [], [], [], set()
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        lab = a.get_actor_label()
        if isinstance(a, unreal.Landscape) or isinstance(a, unreal.DecalActor):
            continue
        loc = a.get_actor_location()
        if lab.startswith("SPI_Lane_"):
            sp = a.get_component_by_class(unreal.SplineComponent)
            n = sp.get_number_of_spline_points()
            pts = [sp.get_location_at_spline_point(i, unreal.SplineCoordinateSpace.WORLD) for i in range(n)]
            lanes.append({"label": lab, "width": a.get_editor_property("PathWidth"),
                          "offset": a.get_editor_property("GroundOffset"), "pts": [[p.x, p.y, p.z] for p in pts]})
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.static_mesh
            if m is None or not c.is_visible():
                continue
            mp = _mesh_path(m)
            if isinstance(c, unreal.InstancedStaticMeshComponent):
                for i in range(c.get_instance_count()):
                    t = c.get_instance_transform(i, True)
                    zs = _zones(t.translation.x, t.translation.y)
                    if zs:
                        items.append(dict(_tf(t), mesh=mp, label=lab, zones=zs, inst=True))
                        meshes.add(mp)
                continue
            if isinstance(c, unreal.SplineMeshComponent):
                wt = c.get_world_transform()
                p0 = wt.transform_location(c.get_start_position())
                zs = _zones(p0.x, p0.y)
                if zs:
                    splines.append({"mesh": mp, "label": lab, "zones": zs, "world": _tf(wt),
                                    "start": list(c.get_start_position().to_tuple()),
                                    "start_t": list(c.get_start_tangent().to_tuple()),
                                    "end": list(c.get_end_position().to_tuple()),
                                    "end_t": list(c.get_end_tangent().to_tuple()),
                                    "axis": str(c.get_forward_axis()),
                                    "s0": list(c.get_start_scale().to_tuple()), "s1": list(c.get_end_scale().to_tuple()),
                                    "o0": list(c.get_start_offset().to_tuple()), "o1": list(c.get_end_offset().to_tuple()),
                                    "r0": c.get_start_roll(), "r1": c.get_end_roll(),
                                    "up": list(c.get_spline_up_dir().to_tuple())})
                    meshes.add(mp)
                continue
            t = c.get_world_transform()
            zs = _zones(t.translation.x, t.translation.y)
            if zs:
                items.append(dict(_tf(t), mesh=mp, label=lab, zones=zs, inst=False))
                meshes.add(mp)
    json.dump({"items": items, "splines": splines, "lanes": lanes, "zones": ZONES}, open(OUT + "asbuilt_zones.json", "w"))
    bad = []
    for mp in sorted(meshes):
        fn = OUT + "meshes/" + mp.rsplit("/", 1)[1] + ".obj"
        if os.path.exists(fn):
            continue
        t = unreal.AssetExportTask()
        t.object = unreal.load_asset(mp)
        t.filename = fn
        t.automated = True
        t.prompt = False
        t.replace_identical = True
        t.exporter = unreal.StaticMeshExporterOBJ()
        if not unreal.Exporter.run_asset_export_task(t):
            bad.append(mp)
    print("readback: %d items, %d spline pieces, %d lanes, %d meshes, export failed %s" % (
        len(items), len(splines), len(lanes), len(meshes), bad))


def crossings():
    """per crossing: lane surface z (ground + GroundOffset), rail head z of the panels there (pivot + 59), deck top."""
    lay = json.load(open("D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/terrain/SPI_layout.json"))
    acts = {a.get_actor_label(): a for a in unreal.EditorLevelLibrary.get_all_level_actors()}
    rails = acts["SPI_Rails"].get_components_by_class(unreal.InstancedStaticMeshComponent)[0]
    head_local = rails.static_mesh.get_bounding_box().max.z
    piv = [rails.get_instance_transform(i, True).translation for i in range(rails.get_instance_count())]
    out = []
    for c in lay["crossings"]:
        tf = [rails.get_instance_transform(i, True) for i in range(rails.get_instance_count())]
        tf = sorted(tf, key=lambda t: math.hypot(t.translation.x - c["x"], t.translation.y - c["y"]))[:4]
        # the rail head right at the crossing point: each nearby panel's top surface there (its pivot + pitch)
        heads = []
        for t in tf:
            inv = t.inverse()
            lp = inv.transform_location(unreal.Vector(c["x"], c["y"], t.translation.z))
            bb = rails.static_mesh.get_bounding_box()
            if bb.min.x - 1 <= lp.x <= bb.max.x + 1:
                heads.append(t.transform_location(unreal.Vector(lp.x, lp.y, head_local)).z)
        rail_head = max(heads) if heads else float("nan")
        joints = []
        for t in tf:                        # z of each panel end nearby: neighbours must meet (no step)
            for xx in (bb.min.x, bb.max.x):
                p = t.transform_location(unreal.Vector(xx, (bb.min.y + bb.max.y) / 2.0, head_local))
                joints.append((round(p.x), round(p.y), round(p.z, 1)))
        lane = acts.get("SPI_Lane_" + c["lane"])
        off = lane.get_editor_property("GroundOffset") if lane else None
        deck = acts.get("SPI_RailPiece_Crossing_" + c["id"])
        dz = deck.get_actor_location().z if deck else None
        dtop = dz + deck.static_mesh_component.static_mesh.get_bounding_box().max.z if deck else None
        signs = [l for l in acts if l.startswith("SPI_Mesh_Andreaskreuz_%s_%s" % (c["lane"], c["rail"]))]
        out.append({"id": c["id"], "lane": c["lane"], "lane_offset": off, "rail_head_z": round(rail_head, 1),
                    "deck_top_z": round(dtop, 1) if dtop is not None else None,
                    "deck_pivot_z": round(dz, 1) if dz is not None else None, "signs": len(signs),
                    "panel_end_heads": sorted(joints)})
    th = {h: acts.get("SPI_RailPiece_DepotThroat_" + h) for h in ("s", "n")}
    print("crossings %s" % json.dumps(out))
    print("throats %s" % {h: (a.get_actor_location().to_tuple() if a else None) for h, a in th.items()})
    json.dump(out, open(OUT + "crossings_readback.json", "w"), indent=1)
    return out


def mi_check():
    """load the MI_SPI_* from disk, snapshot, re-apply spi_map_build's values in memory (save stubbed), compare."""
    import spi_map_build as S
    mel = unreal.MaterialEditingLibrary
    names = [a for a in unreal.EditorAssetLibrary.list_assets(S.DATA, False, False) if "/MI_SPI_" in a]

    def snap(path):
        mi = unreal.load_asset(path.split(".")[0])
        d = {"parent": mi.get_editor_property("parent").get_path_name()}
        for p in mel.get_scalar_parameter_names(mi):
            d["s:" + str(p)] = round(mel.get_material_instance_scalar_parameter_value(mi, p), 4)
        for p in mel.get_vector_parameter_names(mi):
            v = mel.get_material_instance_vector_parameter_value(mi, p)
            d["v:" + str(p)] = [round(v.r, 4), round(v.g, 4), round(v.b, 4), round(v.a, 4)]
        return d
    before = {n: snap(n) for n in names}
    class _EAL:                                  # the real library minus saving
        def __getattr__(self, name):
            if name == "save_loaded_asset":
                return lambda *a, **k: True
            return getattr(unreal.EditorAssetLibrary, name)

    class _UE:
        EditorAssetLibrary = _EAL()

        def __getattr__(self, name):
            return getattr(unreal, name)
    S.unreal = _UE()
    try:
        S.local_concrete("MI_SPI_QuayConcrete", 0.5)
        S.local_concrete("MI_SPI_BridgeDeck", 0.38)
        S.local_water()
        S.dark_rubble_mi()
        for name, (parent, vectors, scalars) in S.LOCAL_MESH_MIS.items():
            S.local_mi(name, parent, vectors=vectors, scalars=scalars)
        dress = json.load(open(S.DRESS_FILE))
        for mat in sorted({e["mat"] for e in dress["decals"]}):
            S.decal_material(mat)
        S.local_mi("MI_SPI_GirderSteel", S.RUIN_KIT + "MI_Berlin_Ruin_Concrete",
                   vectors={"Paint Color": (0.055, 0.055, 0.06, 1.0), "Bare Concrete": (0.085, 0.08, 0.078, 1.0)})
    finally:
        S.unreal = unreal
    after = {n: snap(n) for n in names}
    diffs = {}
    for n in names:
        keys = set(before[n]) | set(after[n])
        d = {k: (before[n].get(k), after[n].get(k)) for k in keys if before[n].get(k) != after[n].get(k)}
        if d:
            diffs[n.rsplit("/", 1)[1]] = d
    print("mi_check: %d MI_SPI_* checked, differing from disk: %s" % (len(names), json.dumps(diffs) if diffs else "none"))
    return diffs
