"""Unreal commandlet: the new movements of the spines (moves.py) into the assets. Run it with apply_moves.sh, which looks at the owner's status first and keeps the old files.

1 imports T_PD_<Name>_Pose, sets PoseFrames of MI_PD_<Name> and widens the box of SM_PD_<Name>;
2 lets MF_PD_SpinePose mix two frames: instance data 2 = the second frame, 3 = its share (0 = as before). The function is changed in place: its pins keep their ids,
  so no material loses a wire (that happens when it is built again).
"""
import json
import os

import unreal

ROOT = "/Game/RTS_Survival/Environment/PurpleDeathGrowth"
MATS = ROOT + "/Materials/Organisms"
STRIPS = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/spines/strips/"
FUNCTION = ROOT + "/Materials/Functions/MF_PD_SpinePose"
mel, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
fails = []
STEPS = os.environ.get("SPM_STEPS", "strips,function").split(",")

CODE = """
// One row per frame, one column per place on the body. Row 0 = the rest: P0 | T0. Row f + 1: dP, swing | rotation vector, scale.
float2 size = float2(96.0, Frames + 1.0);
float x = (Column + 0.5) / size.x;
float y = (clamp(Frame, 0.0, Frames - 1.0) + 1.5) / size.y;
float3 p0 = Pose.SampleLevel(PoseSampler, float2(x, 0.5 / size.y), 0).xyz;
float3 t0 = normalize(Pose.SampleLevel(PoseSampler, float2(x + 0.5, 0.5 / size.y), 0).xyz);
float4 a = Pose.SampleLevel(PoseSampler, float2(x, y), 0);
float4 b = Pose.SampleLevel(PoseSampler, float2(x + 0.5, y), 0);
// a second pose flows into the first: a flinch, or what it did before it attacked or died
BRANCH
if (Blend > 0.001)
{
	float other = (clamp(OtherFrame, 0.0, Frames - 1.0) + 1.5) / size.y;
	a = lerp(a, Pose.SampleLevel(PoseSampler, float2(x, other), 0), saturate(Blend));
	b = lerp(b, Pose.SampleLevel(PoseSampler, float2(x + 0.5, other), 0), saturate(Blend));
}
// needles get thicker with the distance to the camera, or they flicker: at 40 m a bare one is half a pixel wide. In the rest pose, so the fat moves along
float3 d = V - p0 + N * (Column > WidenFrom ? clamp(Distance * Widen - 1.0, 0.0, 4.5) : 0.0);
float3 k = cross(t0, d);
k /= max(length(k), 0.0001);
float s, c;
sincos(a.w, s, c);
float3 e = (d * c + cross(k, d) * s + k * dot(k, d) * (1.0 - c)) * b.w;          // a bristle turns against its mast and grows
float angle = length(b.xyz);
k = b.xyz / max(angle, 0.0001);
sincos(angle, s, c);
e = e * c + cross(k, e) * s + k * dot(k, e) * (1.0 - c);
Turn = b.xyz;
return a.xyz + e - (V - p0);
"""


def check(good, what):
    if not good:
        fails.append(what)
        print("SPM FAIL", what)
    return good


def strips():
    boxes = json.load(open(STRIPS + "boxes.json"))
    for name, box in boxes.items():
        asset = "T_PD_%s_Pose" % name
        task = unreal.AssetImportTask()
        for key, value in dict(filename=STRIPS + asset + ".exr", destination_path=MATS + "/Textures", destination_name=asset, automated=True, replace_existing=True, save=False).items():
            task.set_editor_property(key, value)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        texture = unreal.load_asset(MATS + "/Textures/" + asset)
        for key, value in dict(srgb=False, compression_settings=unreal.TextureCompressionSettings.TC_HDR, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, filter=unreal.TextureFilter.TF_BILINEAR,
                               address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP, never_stream=True, lod_group=unreal.TextureGroup.TEXTUREGROUP_16_BIT_DATA,
                               power_of_two_mode=unreal.TexturePowerOfTwoSetting.NONE).items():
            texture.set_editor_property(key, value)
        size = (texture.blueprint_get_size_x(), texture.blueprint_get_size_y())
        check(size == (96, box["frames"] + 1), "%s size %s" % (asset, size))
        check(eal.save_asset(MATS + "/Textures/" + asset, False), "save " + asset)
        instance = unreal.load_asset(MATS + "/MI_PD_" + name)
        before = mel.get_material_instance_scalar_parameter_value(instance, "PoseFrames")
        mel.set_material_instance_scalar_parameter_value(instance, "PoseFrames", float(box["frames"]))
        mel.update_material_instance(instance)
        now = mel.get_material_instance_scalar_parameter_value(instance, "PoseFrames")
        check(now == box["frames"], "%s PoseFrames %s" % (name, now))
        check(eal.save_asset(MATS + "/MI_PD_" + name, False), "save MI_PD_" + name)
        mesh = unreal.load_asset(ROOT + "/Meshes/SM_PD_" + name)
        old = mesh.get_editor_property("positive_bounds_extension"), mesh.get_editor_property("negative_bounds_extension")
        mesh.set_editor_property("positive_bounds_extension", unreal.Vector(*box["up"]))
        mesh.set_editor_property("negative_bounds_extension", unreal.Vector(*box["down"]))
        check(eal.save_asset(ROOT + "/Meshes/SM_PD_" + name, False), "save SM_PD_" + name)
        print("SPM %s: %d frames (were %d), box + %s - %s (were %s %s)" % (name, now, before, box["up"], box["down"], [round(v) for v in old[0].to_tuple()], [round(v) for v in old[1].to_tuple()]))


def nodes(function, cls):
    return [e for e in unreal.ObjectIterator(cls) if e.get_path_name().startswith(function.get_path_name() + ":")]


def change_function():
    function = unreal.load_asset(FUNCTION)
    pose = [e for e in nodes(function, unreal.MaterialExpressionCustom) if e.get_editor_property("description") == "frame of the pose strip"]
    if not check(len(pose) == 1, "%d nodes of the pose strip" % len(pose)):
        return
    pose = pose[0]
    names = [str(p.get_editor_property("input_name")) for p in pose.get_editor_property("inputs")]
    print("SPM inputs before", names)
    if "Blend" not in names:
        pins = list(pose.get_editor_property("inputs"))                     # copies keep their wires
        for name in ("OtherFrame", "Blend"):
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        pose.set_editor_property("inputs", pins)
        for n, (name, index) in enumerate((("OtherFrame", 2), ("Blend", 3))):
            data = mel.create_material_expression_in_function(function, unreal.MaterialExpressionPerInstanceCustomData, -900, 1250 + 110 * n)
            data.set_editor_property("const_default_value", 0.0)
            data.set_editor_property("data_index", index)
            check(mel.connect_material_expressions(data, "", pose, name), "link " + name)
    pose.set_editor_property("code", CODE)
    mel.update_material_function(function)
    check(eal.save_asset(FUNCTION, False), "save the function")
    print("SPM inputs now", [str(p.get_editor_property("input_name")) for p in pose.get_editor_property("inputs")], mel.get_num_material_expressions_in_function(function), "nodes")


if "strips" in STEPS:
    strips()
if "function" in STEPS:
    change_function()
print("SPM_DONE fails=%d %s" % (len(fails), "; ".join(fails)))
