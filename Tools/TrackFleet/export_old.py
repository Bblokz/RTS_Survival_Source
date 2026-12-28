"""Writes the geometry of every old tracked chassis mesh (points, triangles, slots, bones, uvs) to Saved/TrackFleet/old/<mesh>.json
and who refers to the mesh, its skeleton, its physics asset and its anim Blueprints. Read only."""
import json
import re
import unreal

ROOT = "D:/UE5Projects/RTS_Survival/Saved/TrackFleet/"
WHEELED = "Opel|Puma|Zil|Ba11|231|BM13|GAZMM|SovietTanker|Keubel|Sdkfz221|BTR152|ZIS5V|Runner_Wheels|LiveTracks"
Q, W, AR = unreal.GeometryScript_MeshQueries, unreal.GeometryScript_BoneWeights, unreal.AssetRegistryHelpers.get_asset_registry()


def last(result, kind=None):
    return result[-1] if isinstance(result, tuple) else result


def referencers(package):
    options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
    return sorted(str(n) for n in (AR.get_referencers(package, options) or []))


def geometry(mesh, level):
    dm = unreal.DynamicMesh()
    lod = unreal.GeometryScriptMeshReadLOD()
    lod.set_editor_property("lod_index", level)
    unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(mesh, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), lod)
    unreal.GeometryScript_MeshRepair.compact_mesh(dm)
    n, t = Q.get_num_vertex_i_ds(dm), Q.get_num_triangle_i_ds(dm)
    points, bones, tris, slots, uvs = [], [], [], [], []
    for i in range(n):
        p = Q.get_vertex_position(dm, i)
        p = p[0] if isinstance(p, tuple) else p
        points.append([round(p.x, 3), round(p.y, 3), round(p.z, 3)])
        r = W.get_largest_vertex_bone_weight(dm, i)
        weight = next((x for x in (r if isinstance(r, tuple) else (r,)) if isinstance(x, unreal.GeometryScriptBoneWeight)), None)
        bones.append(weight.bone_index if weight else -1)
    for i in range(t):
        v = Q.get_triangle_indices(dm, i)
        v = v[0] if isinstance(v, tuple) else v
        tris.append([v.x, v.y, v.z])
        s = unreal.GeometryScript_Materials.get_triangle_material_id(dm, i)
        slots.append(s[0] if isinstance(s, tuple) else s)
        u = [x for x in Q.get_triangle_u_vs(dm, 0, i) if isinstance(x, unreal.Vector2D)]
        uvs.append([[round(x.x, 4), round(x.y, 4)] for x in u])
    return {"points": points, "bone": bones, "tris": tris, "slots": slots, "uv": uvs}


def main():
    data = json.load(open(ROOT + "inventory.json"))
    meshes, anims = {}, {}
    for v in data["vehicles"].values():
        for c in v["components"]:
            if c.get("mesh") and c["name"] in ("TrackMesh", "Chasis") and not re.search(WHEELED, c["mesh"].split("/")[-1]):
                meshes[c["mesh"]] = 1
                if c["anim"]:
                    anims.setdefault(c["mesh"], set()).add(c["anim"].split(".")[0])
    refs = {}
    for path in sorted(meshes):
        mesh = unreal.load_asset(path)
        modifier = unreal.SkeletonModifier()
        modifier.set_skeletal_mesh(mesh)
        out = geometry(mesh, 0)
        out["bone_names"] = [str(b) for b in modifier.get_all_bone_names()]
        json.dump(out, open(ROOT + "old/" + path.split("/")[-1] + ".json", "w"))
        info = data["meshes"][path]
        refs[path] = {"mesh": referencers(path), "skeleton": [info["skeleton"], referencers(info["skeleton"])],
                      "physics": [info["physics"], referencers(info["physics"]) if info["physics"] else []],
                      "anims": {a: referencers(a) for a in sorted(anims.get(path, []))}}
        print("ZZ", path.split("/")[-1], len(out["points"]), len(out["tris"]), "bones used", len(set(out["bone"])))
    json.dump(refs, open(ROOT + "refs.json", "w"), indent=1)
    print("ZZ done", len(meshes))


main()
