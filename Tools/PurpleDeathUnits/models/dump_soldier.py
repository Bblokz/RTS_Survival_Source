"""Reads the soldier that the Purple Death takes over: skin with weights, bones as he stands in his file, the levels of detail, and his real poses from the animations that his own
animation class uses. Changes and saves nothing. Run by run_ue.sh. Writes Saved/PurpleFaction/units/models/Hosts/Soldier.json and SoldierPoses.json."""
import json
import re
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/models")
from unit_common import ROOT

BODY = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/SK_RussianSoldier"
UNIT = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Rus/RusBasic/Rus_Inf_Mosin"
Q, L, W, P = unreal.GeometryScript_MeshQueries, unreal.GeometryScript_List, unreal.GeometryScript_BoneWeights, unreal.AnimPoseExtensions
only = lambda result, kind: next((x for x in (result if isinstance(result, tuple) else (result,)) if isinstance(x, kind)), None)
row = lambda t: [round(q, 5) for q in (t.translation.x, t.translation.y, t.translation.z, t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w, t.scale3d.x)]
bad = []
mesh = unreal.load_asset(BODY)
skeleton = mesh.get_editor_property("skeleton")
m = unreal.SkeletonModifier()
m.set_skeletal_mesh(mesh)
names = [str(n) for n in m.get_all_bone_names()]
bones = [dict(name=n, parent=str(m.get_parent_name(n)), world=row(m.get_bone_transform(n, True))) for n in names]
stand = skeleton.get_reference_pose()
master = [str(n) for n in P.get_bone_names(stand)]
off = 0
for b in bones:
    if b["name"] in master:
        t = P.get_ref_bone_pose(stand, b["name"], unreal.AnimPoseSpaces.WORLD)
        b["skeleton_world"] = row(t)
        off = max(off, max(abs(x - y) for x, y in zip(b["world"][:3], b["skeleton_world"][:3])))
print("PDU soldier bones", len(names), "in the skeleton", len(master), "same order", names == master, "largest difference of place", off)
subsystem = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
levels = subsystem.get_lod_count(mesh)
sizes = [i.get_editor_property("screen_size").get_editor_property("default") for i in mesh.get_editor_property("lod_info")]
lods = []
for level in range(levels):
    d, lod = unreal.DynamicMesh(), unreal.GeometryScriptMeshReadLOD()
    lod.set_editor_property("lod_index", level)
    unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(mesh, d, unreal.GeometryScriptCopyMeshFromAssetOptions(), lod)
    points = [[round(q, 3) for q in (v.x, v.y, v.z)] for v in L.convert_vector_list_to_array(only(Q.get_all_vertex_positions(d, False), unreal.GeometryScriptVectorList))]
    ids = L.convert_index_list_to_array(only(Q.get_all_triangle_i_ds(d), unreal.GeometryScriptIndexList))
    out = dict(points=points, faces=[], uvs=[], weights=[], triangles=len(ids))
    print("PDU soldier level", level, "triangles", len(ids), "points", len(points), "screen", sizes[level] if level < len(sizes) else None)
    if level == 0:
        for t in ids:
            v = only(Q.get_triangle_indices(d, t), unreal.IntVector)
            out["faces"].append([v.x, v.y, v.z])
            out["uvs"].append([[round(u.x, 5), round(u.y, 5)] for u in Q.get_triangle_u_vs(d, 0, t) if isinstance(u, unreal.Vector2D)])
        for v in range(len(points)):
            got = W.get_vertex_bone_weights(d, v)
            got = next((x for x in (got if isinstance(got, tuple) else (got,)) if isinstance(x, unreal.Array)), [])
            out["weights"].append([[w.bone_index, round(w.weight, 4)] for w in got])
        lods.append(out)
json.dump(dict(bones=bones, lods=lods, triangles=[len(lods[0]["faces"])], screen=sizes), open(ROOT + "Hosts/Soldier.json", "w"))

# animations: everything that his class leads to
registry = unreal.AssetRegistryHelpers.get_asset_registry()
options = unreal.AssetRegistryDependencyOptions(True, True, True, True, True)
cls = unreal.load_class(None, UNIT + "." + UNIT.split("/")[-1] + "_C")
actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(cls, unreal.Vector(0, 0, 0))
body = next(c for c in actor.get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name() == "CharacterMesh0")
brain = body.get_editor_property("anim_class")
space = unreal.RelativeTransformSpace.RTS_WORLD
gun = next(c for c in actor.get_components_by_class(unreal.ChildActorComponent) if c.get_name() == "Weapon").get_world_transform()
bone = str(body.get_socket_bone_name("GunSocket"))
seat = dict(bone=bone, gun=row(unreal.MathLibrary.make_relative_transform(gun, body.get_socket_transform(bone, space))), sockets={str(n): str(body.get_socket_bone_name(n)) for n in body.get_all_socket_names()})
print("PDU gun seat", seat["bone"], seat["gun"], "physics", mesh.get_editor_property("physics_asset"), "material", [m.material_interface.get_path_name() for m in mesh.materials])
json.dump(seat, open(ROOT + "Hosts/SoldierGun.json", "w"))
print("PDU anim class", brain.get_path_name() if brain else None)
seen, ring, clips = set(), [brain.get_path_name().split(".")[0]], []
for _ in range(4):
    after = []
    for path in ring:
        for dep in registry.get_dependencies(path, options) or []:
            dep = str(dep)
            if dep in seen or not dep.startswith("/Game"):
                continue
            seen.add(dep)
            asset = registry.get_assets_by_package_name(dep)
            kind = str(asset[0].asset_class_path.asset_name) if asset else ""
            if kind == "AnimSequence":
                clips.append(dep)
            elif kind in ("AnimMontage", "BlendSpace", "BlendSpace1D", "AimOffsetBlendSpace", "AimOffsetBlendSpace1D", "AnimBlueprint", "AnimComposite"):
                after.append(dep)
    ring = after
poses, wanted = {}, re.compile(r"walk|run|sprint|fire|prone|crouch|death|die|idle|aim|reload|crawl|jog|march|roll|slide|drill|equip|throw", re.I)
setting = unreal.AnimPoseEvaluationOptions()
setting.set_editor_property("optional_skeletal_mesh", mesh)
for path in sorted(clips):
    clip = unreal.load_asset(path)
    long, additive = clip.get_play_length(), str(clip.get_editor_property("additive_anim_type"))
    ours = clip.get_editor_property("target_skeleton") if False else None
    keep = bool(wanted.search(path.split("/")[-1])) and "NO" in additive.upper().replace("AAT_", "").split(".")[-1][:4]
    print("PDU clip", path.replace("/Game/RTS_Survival/", ""), "%.2f s" % long, additive, "taken" if keep else "")
    if not keep or "TeamWeaponAnims" in path:
        continue
    try:
        rows = []
        for k in range(5):
            at = long * k / 5 if not re.search("death|die", path, re.I) else long * k / 4 * .999
            pose = P.get_anim_pose_at_time(clip, at, setting)
            rows.append(dict(time=round(at, 3), bones=[row(P.get_bone_pose(pose, n, unreal.AnimPoseSpaces.WORLD)) for n in names]))
        poses[path.split("/")[-1]] = rows
    except Exception as error:  # noqa
        bad.append(path.split("/")[-1])
        print("PDU_FAIL", path, str(error)[:200])
json.dump(poses, open(ROOT + "Hosts/SoldierPoses.json", "w"))
print("PDU_DONE bad=%d %s" % (len(bad), bad))
