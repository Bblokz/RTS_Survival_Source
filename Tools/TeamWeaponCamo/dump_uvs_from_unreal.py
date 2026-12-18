"""Headless: reads SK_FlakwithWheels' LOD0 triangles, positions and UV0 straight from Unreal (Geometry Script),
because the FBX round trip through Blender gave UVs that do not match what the game samples.
Writes Saved/TeamWeaponCamo/flak88/mesh/flak88_unreal.obj (cm, Unreal axes, UV as Unreal: v down)."""
import unreal

MESH = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Mesh/SK_FlakwithWheels"
OUT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/flak88/mesh/flak88_unreal.obj"
try:
    skeletal = unreal.load_asset(MESH)
    mesh = unreal.DynamicMesh()
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    lod = unreal.GeometryScriptMeshReadLOD()
    mesh, outcome = unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(skeletal, mesh, options, lod)
    unreal.log(f"TWCAMO copy outcome={outcome} tris={mesh.get_triangle_count()}")
    queries = unreal.GeometryScript_MeshQueries
    for name in ("get_all_vertex_positions", "get_all_triangle_indices", "get_triangle_indices"):
        unreal.log("TWCAMO doc " + name + ": " + (getattr(queries, name).__doc__ or "").split("\n")[0])
    unreal.log("TWCAMO doc interp: " + (queries.get_interpolated_triangle_uv.__doc__ or "").split("\n")[0])
    vertex_count = mesh.get_vertex_count() if hasattr(mesh, "get_vertex_count") else queries.get_vertex_count(mesh)
    triangle_count = mesh.get_triangle_count()
    lines = []
    for vertex in range(vertex_count):
        result = queries.get_vertex_position(mesh, vertex)
        p = next(r for r in (result if isinstance(result, tuple) else (result,)) if hasattr(r, "z"))
        lines.append(f"v {p.x:.4f} {p.y:.4f} {p.z:.4f}")
    uv_index = 1
    faces = []
    for t in range(triangle_count):
        tri = queries.get_triangle_indices(mesh, t)[0]
        for corner in ((1, 0, 0), (0, 1, 0), (0, 0, 1)):
            result = queries.get_interpolated_triangle_uv(mesh, 0, t, unreal.Vector(*corner))
            uv = next(r for r in (result if isinstance(result, tuple) else (result,)) if isinstance(r, unreal.Vector2D))
            lines.append(f"vt {uv.x:.6f} {uv.y:.6f}")
        faces.append(f"f {tri.x + 1}/{uv_index} {tri.y + 1}/{uv_index + 1} {tri.z + 1}/{uv_index + 2}")
        uv_index += 3
    with open(OUT, "w") as handle:
        handle.write("\n".join(lines + faces) + "\n")
    unreal.log(f"TWCAMO wrote {vertex_count} vertices {len(faces)} faces")
except Exception as error:
    import traceback
    unreal.log_error("TWCAMO failed " + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
