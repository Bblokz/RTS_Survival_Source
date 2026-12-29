"""Lists the material instances of the spines: parent, values the parent does not know, textures without an alpha channel where M_PD_Spine reads bone from it.
Changes nothing. An instance keeps a value when its parent loses the parameter; the value then does nothing, until a parent gets one of that name again."""
import unreal

ROOT = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/"
NAMES = ["Lancet_A", "Lancet_B", "Lancet_C", "Tusk", "Scythe", "Quill", "Bulge_S", "Bulge_L", "ScytheStump", "QuillStump", "TuskStump", "Needle", "RootCord", "RootCord_B", "RootKnot",
         "Swallowed_Light", "Swallowed_Medium", "Swallowed_Heavy"]
mel = unreal.MaterialEditingLibrary
bad = 0
for name in NAMES:
    instance = unreal.load_asset(ROOT + "MI_PD_" + name)
    parent = instance.get_editor_property("parent")
    known = {str(n) for f in (mel.get_scalar_parameter_names, mel.get_vector_parameter_names, mel.get_texture_parameter_names, mel.get_static_switch_parameter_names) for n in f(parent)}
    stored = [str(v.get_editor_property("parameter_info").get_editor_property("name")) for key in ("scalar_parameter_values", "vector_parameter_values", "texture_parameter_values") for v in instance.get_editor_property(key)]
    unknown = set(stored) - known - {"BoneFromAlpha"}                            # that one waits for pd-look's next save of MF_PD_Skin
    notes = ["unknown to the parent: %s" % sorted(unknown)] if unknown else []
    if parent.get_name() == "M_PD_Spine" and "BoneFromAlpha" not in stored:
        notes.append("BoneFromAlpha is not stored")
    if "WetSkin" in {str(n) for n in mel.get_static_switch_parameter_names(instance)} - known:
        notes.append("WetSkin left behind")
    mask = mel.get_material_instance_texture_parameter_value(instance, "MaskMap")
    if parent.get_name() == "M_PD_Spine" and mask.get_editor_property("compression_no_alpha"):
        notes.append(mask.get_name() + " has no alpha")
    if parent.get_name() == "M_PD_Spine" and "BoneFromAlpha" in known and mel.get_material_instance_scalar_parameter_value(instance, "BoneFromAlpha") < 1:
        notes.append("BoneFromAlpha is 0: no bone")
    if name == "Bulge_L" and not ("UseCrackLight" in known and mel.get_material_instance_static_switch_parameter_value(instance, "UseCrackLight")
                                  and mel.get_material_instance_scalar_parameter_value(instance, "CrackGlow") > 0):
        notes.append("no light in the cracks: run build_crack_light.py")
    bad += bool(notes)
    print("SP instance %-18s parent %-18s mask %-22s %d values %s" % (name, parent.get_name(), mask.get_name(), len(stored), ("ok" + ("" if "BoneFromAlpha" in known or parent.get_name() != "M_PD_Spine" else ", BoneFromAlpha waits for the function")) if not notes else "BAD " + "; ".join(notes)))
print("SP_DONE bad=%d" % bad)
