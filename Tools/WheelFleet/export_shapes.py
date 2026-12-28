"""Geometry of the Puma chassis and hull, for work without the editor: Saved/WheelFleet/facts/<mesh>.json (run_py.sh). Read only."""
import json
import unreal
OUT = "D:/UE5Projects/RTS_Survival/Saved/WheelFleet/facts/"
P = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Puma/"
Q, W = unreal.GeometryScript_MeshQueries, unreal.GeometryScript_BoneWeights
SUB, LIB = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
first = lambda r: r[0] if isinstance(r, tuple) else r
for name in ("SK_Puma_Wheels", "SM_PumaHull"):
    asset, dm = unreal.load_asset(P + "Meshes/" + name), unreal.DynamicMesh()
    skeletal = isinstance(asset, unreal.SkeletalMesh)
    copy = unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh if skeletal else unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh
    copy(asset, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    unreal.GeometryScript_MeshRepair.compact_mesh(dm)
    out = {"points": [], "bone": [], "tris": []}
    for i in range(Q.get_num_vertex_i_ds(dm)):
        p = first(Q.get_vertex_position(dm, i))
        out["points"].append([round(p.x, 2), round(p.y, 2), round(p.z, 2)])
        if skeletal:
            r = W.get_largest_vertex_bone_weight(dm, i)
            out["bone"].append(next(x.bone_index for x in r if isinstance(x, unreal.GeometryScriptBoneWeight)))
    for i in range(Q.get_num_triangle_i_ds(dm)):
        t = first(Q.get_triangle_indices(dm, i))
        out["tris"].append([t.x, t.y, t.z])
    if skeletal:
        m = unreal.SkeletonModifier(); m.set_skeletal_mesh(asset)
        out["bone_names"] = [str(b) for b in m.get_all_bone_names()]
    json.dump(out, open(OUT + name + ".json", "w"))
    print("ZZ", name, len(out["points"]), len(out["tris"]))
bp, rows = unreal.load_asset(P + "Ger_ArmoredCar_Puma"), []
for h in SUB.k2_gather_subobject_data_for_blueprint(bp):
    d = SUB.k2_find_subobject_data_from_handle(h); o = LIB.get_object_for_blueprint(d, bp)
    if isinstance(o, unreal.SceneComponent):
        l, s = o.get_editor_property("relative_location"), o.get_editor_property("relative_scale3d")
        mesh = o.get_editor_property("static_mesh").get_name() if isinstance(o, unreal.StaticMeshComponent) and o.get_editor_property("static_mesh") else ""
        rows.append([str(LIB.get_variable_name(d)), o.get_class().get_name(), mesh, [l.x, l.y, l.z], str(o.get_editor_property("relative_rotation")), [s.x, s.y, s.z]])
json.dump(rows, open(OUT + "puma_components.json", "w"), indent=0)
for r in rows: print("ZZ", r)
