"""Read only (run_py.sh): how far the fixed clips steer and lift each wheel, and what the clips move besides wheels. Saved/WheelFleet/facts/old_clips.json"""
import json
import math
import unreal
F = "D:/UE5Projects/RTS_Survival/Saved/WheelFleet/facts/"
fleet, out = json.load(open(F + "fleet.json")), {}
registry = unreal.AssetRegistryHelpers.get_asset_registry()
X = unreal.AnimPoseExtensions
for name, info in fleet.items():
    mesh = unreal.load_asset(info["mesh"])
    skeleton = mesh.get_editor_property("skeleton")
    facts = json.load(open(F + name + ".json"))
    clips = out[name] = {}
    folder = info["mesh"].rsplit("/", 2)[0]
    if name == "SK_Sdkfz221_Wheels": folder = info["mesh"].rsplit("/", 1)[0]
    for data in registry.get_assets_by_path(folder, recursive=True):
        if str(data.asset_class_path.asset_name) != "AnimSequence":
            continue
        clip = data.get_asset()
        if clip.get_editor_property("skeleton") != skeleton if hasattr(clip, "skeleton") else False:
            continue
        if str(data.get_tag_value("Skeleton")).split("'")[1] != skeleton.get_path_name():
            continue
        length, moved = clip.get_play_length(), {}
        options = unreal.AnimPoseEvaluationOptions()
        for step in range(9):
            pose = X.get_anim_pose_at_time(clip, length * step / 8, options)
            for bone in facts["bone_names"]:
                now, rest = (get(pose, bone, unreal.AnimPoseSpaces.WORLD) for get in (X.get_bone_pose, X.get_ref_bone_pose))
                turn = now.rotation.multiply(rest.rotation.inversed())
                axle = turn.rotate_vector(unreal.Vector(0, 1, 0))       # the axle of a wheel only turns with steering
                yaw = math.degrees(math.atan2(-axle.x, axle.y))
                yaw = (yaw + 90) % 180 - 90
                shift = max(abs(a - b) for a, b in zip(now.translation.to_tuple(), rest.translation.to_tuple()))
                old = moved.get(bone, [0, 0, 0])
                moved[bone] = [round(max(old[0], abs(yaw)), 1), round(max(old[1], shift), 1), round(max(old[2], math.degrees(2 * math.acos(min(1, abs(turn.w))))), 1)]
        clips[str(data.asset_name)] = {b: m for b, m in moved.items() if m[0] > 0.5 or m[1] > 0.5 or m[2] > 0.5}
    steer = {}
    for clip in clips.values():
        for b, m in clip.items(): steer[b] = max(steer.get(b, 0), m[0])
    print("ZZ", name, len(clips), "clips, greatest steering", steer)
json.dump(out, open(F + "old_clips.json", "w"), indent=1)
print("ZZ done")
