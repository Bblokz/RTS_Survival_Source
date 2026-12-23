"""Read-only, headless: dumps LOD0 (cm, Unreal axes), UV0, material slot and strongest bone of the meshes that share a gun
texture but were not in the veterancy camo dump, and exports the ML-20 pit atlas. Output: Saved/SovietGunTeamColor/meshes."""
import json, os, sys, traceback
import unreal
ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
OUT = "D:/UE5Projects/RTS_Survival/Saved/SovietGunTeamColor/"
NAMES = ["SK_ML20Pit_Gun", "SK_AmpulometPit_Gun", "SM_Bofors_Base", "Zis-3_HullWeapon", "SM_B4_Cartridge", "SM_B4_Trolley",
         "SM_B4_Crane", "SM_ML20Pit_Shell"]
TEXTURES = ["T_ML20_Atlas_D", "T_ML20_Atlas_ORM"]
R = {"log": [], "errors": [], "meshes": {}}
first = lambda r, k: next(v for v in (r if isinstance(r, tuple) else (r,)) if isinstance(v, k))
for d in ("meshes", "textures"):
    os.makedirs(OUT + d, exist_ok=True)
try:
    reg = unreal.AssetRegistryHelpers.get_asset_registry(); reg.search_all_assets(True)
    found = {str(a.asset_name): str(a.package_name) for a in reg.get_assets_by_path("/Game/RTS_Survival/Blueprints", True)
             if str(a.asset_name) in NAMES + TEXTURES}
    Q = unreal.GeometryScript_MeshQueries
    for n in NAMES:
        mesh = unreal.load_asset(found[n]); sk = isinstance(mesh, unreal.SkeletalMesh); d = unreal.DynamicMesh()
        f = unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh if sk else unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh
        d, _ = f(mesh, d, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
        nv = Q.get_vertex_count(d) if hasattr(Q, "get_vertex_count") else d.get_vertex_count(); nt = d.get_triangle_count(); L, F, M, Bo = [], [], [], []
        for i in range(nv):
            p = first(Q.get_vertex_position(d, i), unreal.Vector); L.append("v %.4f %.4f %.4f" % (p.x, p.y, p.z))
            if sk:
                w = first(unreal.GeometryScript_BoneWeights.get_largest_vertex_bone_weight(d, i, unreal.GeometryScriptBoneWeightProfile()), unreal.GeometryScriptBoneWeight)
                Bo.append(str(w.get_editor_property("bone_index")))
        for t in range(nt):
            tri = Q.get_triangle_indices(d, t)[0]
            for c in ((1, 0, 0), (0, 1, 0), (0, 0, 1)):
                u = first(Q.get_interpolated_triangle_uv(d, 0, t, unreal.Vector(*c)), unreal.Vector2D); L.append("vt %.6f %.6f" % (u.x, u.y))
            F.append("f %d/%d %d/%d %d/%d" % (tri.x + 1, 3 * t + 1, tri.y + 1, 3 * t + 2, tri.z + 1, 3 * t + 3))
            M.append(str(first(unreal.GeometryScript_Materials.get_triangle_material_id(d, t), int)))
        open(OUT + "meshes/%s.obj" % n, "w").write("\n".join(L + F) + "\n"); open(OUT + "meshes/%s.mat" % n, "w").write("\n".join(M) + "\n")
        if sk:
            open(OUT + "meshes/%s.bone" % n, "w").write("\n".join(Bo) + "\n")
        slots = [m.get_editor_property("material_interface") for m in mesh.get_editor_property("materials" if sk else "static_materials")]
        R["meshes"][n] = [s.get_name() if s else None for s in slots]; R["log"].append("%s v%d t%d %s" % (n, nv, nt, R["meshes"][n]))
    for n in TEXTURES:
        t = unreal.AssetExportTask(); t.object = unreal.load_asset(found[n]); t.filename = OUT + "textures/%s.png" % n
        t.automated = True; t.prompt = False; t.replace_identical = True
        R["log"].append("%s %s" % (n, unreal.Exporter.run_asset_export_task(t)))
except Exception:
    R["errors"].append(traceback.format_exc())
json.dump(R, open(ARGS["report"], "w"), indent=1)
