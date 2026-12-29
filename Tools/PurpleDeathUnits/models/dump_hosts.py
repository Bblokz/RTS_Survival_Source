"""Reads what the Purple Death takes over: tanks and soldiers, part by part, at full detail with texture places, sockets and materials. Changes and saves nothing.
Run by run_ue.sh. PDU_HOSTS=T34 (names below). Writes Saved/PurpleFaction/units/models/Hosts/<name>.json and the colour pictures as png, for fitting and for pictures."""
import json
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/models")
from unit_common import ROOT

B = "/Game/RTS_Survival/Blueprints/"
HOSTS = dict(T34=B + "GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3485", T34Soviet=B + "GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3485_Soviet",
             Mauser=B + "Squads/SquadUnits/Ger/Ger_Inf_Mauser", Mosin=B + "Squads/SquadUnits/Rus/RusBasic/Rus_Inf_Mosin")
OUT = ROOT + "Hosts/"
os.makedirs(OUT, exist_ok=True)
Q, L, M = unreal.GeometryScript_MeshQueries, unreal.GeometryScript_List, unreal.MaterialEditingLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
bad, pictures = [], {}
vec = lambda v: [round(v.x, 3), round(v.y, 3), round(v.z, 3)]
only = lambda result, kind: next((x for x in (result if isinstance(result, tuple) else (result,)) if isinstance(x, kind)), None)


def geometry(mesh):
    d = unreal.DynamicMesh()
    lod = unreal.GeometryScriptMeshReadLOD()
    lod.set_editor_property("lod_index", 0)
    copy = unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh if isinstance(mesh, unreal.StaticMesh) else unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh
    copy(mesh, d, unreal.GeometryScriptCopyMeshFromAssetOptions(), lod)
    points = [vec(v) for v in L.convert_vector_list_to_array(only(Q.get_all_vertex_positions(d, False), unreal.GeometryScriptVectorList))]
    ids = L.convert_index_list_to_array(only(Q.get_all_triangle_i_ds(d), unreal.GeometryScriptIndexList))
    faces, uvs, slots = [], [], []
    for t in ids:
        v = Q.get_triangle_indices(d, t)
        v = only(v, unreal.IntVector)
        got = [x for x in Q.get_triangle_u_vs(d, 0, t) if isinstance(x, unreal.Vector2D)]
        faces.append([v.x, v.y, v.z]), uvs.append([[round(u.x, 5), round(u.y, 5)] for u in got])
        slot = unreal.GeometryScript_Materials.get_triangle_material_id(d, t)
        slots.append(only(slot, int) if isinstance(slot, tuple) else int(slot))
    return points, faces, uvs, slots


def picture(texture):
    name = texture.get_name()
    if name not in pictures and name not in os.environ.get("PDU_PICTURES", "").split(","):      # the exporter ends the whole run on a picture it does not know, so only the asked ones
        pictures[name] = False
    elif name not in pictures:
        task = unreal.AssetExportTask()
        for key, value in dict(object=texture, filename=OUT + name + ".png", automated=True, prompt=False, replace_identical=True, exporter=unreal.TextureExporterPNG()).items():
            task.set_editor_property(key, value)
        pictures[name] = bool(unreal.Exporter.run_asset_export_task(task))
    return name


def material(mi):
    if not mi:
        return None
    row = dict(path=mi.get_path_name().split(".")[0], base=mi.get_base_material().get_path_name().split(".")[0], textures={}, numbers={}, vectors={})
    try:
        for key in M.get_texture_parameter_names(mi):
            t = M.get_material_instance_texture_parameter_value(mi, key) if isinstance(mi, unreal.MaterialInstanceConstant) else M.get_material_default_texture_parameter_value(mi, key)
            if isinstance(t, unreal.Texture2D):
                row["textures"][str(key)] = [t.get_path_name().split(".")[0], picture(t) if t.blueprint_get_size_x() <= 4096 else ""]
        row["used"] = [t.get_path_name().split(".")[0] for t in M.get_used_textures(mi.get_base_material())][:12]
        for t in M.get_used_textures(mi.get_base_material()) if not row["textures"] else ():
            if isinstance(t, unreal.Texture2D):
                picture(t)
    except Exception as error:  # noqa: the shape matters more than its paint
        row["error"] = str(error)[:200]
    return row


def parts_of(actor):
    found = [(actor, c) for c in actor.get_components_by_class(unreal.SceneComponent)]
    for child in actor.get_components_by_class(unreal.ChildActorComponent):
        inner = child.get_editor_property("child_actor")
        found += parts_of(inner) if inner else []
    return found


for name in os.environ.get("PDU_HOSTS", ",".join(HOSTS)).split(","):
    try:
        cls = unreal.load_class(None, HOSTS[name] + "." + HOSTS[name].split("/")[-1] + "_C")
        actor = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0))
        rows = []
        for owner, part in parts_of(actor):
            t, above = part.get_world_transform(), part.get_attach_parent()
            r = dict(owner=owner.get_class().get_name(), name=part.get_name(), type=part.get_class().get_name(), above=above.get_name() if above else "", socket=str(part.get_attach_socket_name()),
                     at=vec(t.translation), scale=vec(t.scale3d), turn=[t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w], visible=part.is_visible(), hidden=part.get_editor_property("hidden_in_game"))
            mesh = part.get_editor_property("static_mesh") if isinstance(part, unreal.StaticMeshComponent) else part.get_skeletal_mesh_asset() if isinstance(part, unreal.SkeletalMeshComponent) else None
            if mesh:
                r["mesh"] = mesh.get_path_name().split(".")[0]
                r["points"], r["faces"], r["uvs"], r["slots"] = geometry(mesh)
                r["materials"] = [material(m) for m in part.get_materials()]
                r["sockets"] = {str(n): [vec(part.get_socket_transform(n, unreal.RelativeTransformSpace.RTS_COMPONENT).translation), str(part.get_socket_bone_name(n)) if isinstance(part, unreal.SkeletalMeshComponent) else ""]
                                for n in part.get_all_socket_names()}
                if isinstance(mesh, unreal.SkeletalMesh):
                    r["skeleton"] = mesh.get_editor_property("skeleton").get_path_name().split(".")[0]
                    r["bones"] = [[str(part.get_bone_name(k)), str(part.get_parent_bone(part.get_bone_name(k)))] + [vec(x) for x in (lambda q: (q.translation, q.rotation.rotator().get_forward_vector()))(
                        part.get_socket_transform(part.get_bone_name(k), unreal.RelativeTransformSpace.RTS_COMPONENT))] for k in range(part.get_num_bones())]
                print("PDU part", name, r["name"], "under", r["above"], r["socket"], r["mesh"], "at", r["at"], "triangles", len(r["faces"]), "sockets", list(r["sockets"])[:20], "bones", len(r.get("bones", [])),
                      [m and m["path"].split("/")[-1] for m in r["materials"]])
            rows.append(r)
        json.dump(rows, open(OUT + name + ".json", "w"))
        actors.destroy_actor(actor)
    except Exception as error:  # noqa: the next host does not depend on it
        import traceback
        bad.append(name)
        print("PDU_FAIL", name, traceback.format_exc().replace("\n", " | ")[:900])
print("PDU pictures", pictures)
print("PDU_DONE bad=%d %s" % (len(bad), bad))
