"""Editor commandlet Python (run with ../RunningGear/run_py.sh). Writes where the bones of every gun stand in its reference
pose and with its trails packed, to Saved/TowFleet/poses.json. Saved/TowFleet/guns.json says which animation is which."""
import json, re
import unreal
R = "D:/UE5Projects/RTS_Survival/Saved/TowFleet/"
P = unreal.AnimPoseExtensions
row = lambda t: {"at": [t.translation.x, t.translation.y, t.translation.z],
                 "quat": [t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w],
                 "scale": [t.scale3d.x, t.scale3d.y, t.scale3d.z]}
out = {}
for gun, data in json.load(open(R + "guns.json")).items():
    for part in data["components"]:
        if "Skeletal" not in part["class"] or not part.get("mesh") or not part.get("Sequences"):
            continue
        mesh = unreal.load_asset(part["mesh"])
        found = re.search(r"PackedSequence=\"?[^'\"]*'([^']+)'", part["Sequences"])
        name = part["mesh"].split(".")[-1]
        entry = out.setdefault(name, {"mesh": part["mesh"], "guns": [], "packed_animation": found.group(1) if found else None, "bones": {}})
        entry["guns"].append(gun)
        if entry["bones"] or not found:
            continue
        options = unreal.AnimPoseEvaluationOptions()
        options.set_editor_property("optional_skeletal_mesh", mesh)
        pose = P.get_anim_pose_at_time(unreal.load_asset(found.group(1)), 0.0, options)
        for bone in P.get_bone_names(pose):
            entry["bones"][str(bone)] = {"ref": row(P.get_ref_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD)),
                                         "packed": row(P.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD))}
        print("ZZ", name, len(entry["bones"]), entry["packed_animation"])
json.dump(out, open(R + "poses.json", "w"), indent=1)
print("ZZ done", len(out))
