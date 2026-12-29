"""Prints which surfaces the weapons of the units have an effect for, in the class and in the copy that sits in each unit. Read only."""
import unreal

HOME = "/Game/RTS_Survival/Units/PurpleDeath/"
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
BFL = unreal.SubobjectDataBlueprintFunctionLibrary


def show(what, vfx):
    rows = vfx.get_editor_property("surface_impact_effects")
    print("PDPLAY vfx", what, [str(key) for key in rows.keys()], vfx.get_editor_property("launch_sound"))


def default(path):
    return unreal.get_default_object(unreal.load_asset(HOME + path).generated_class())


show("sting class", default("Crawler/BP_PD_CrawlerSting").get_editor_property("stab_vfx"))
show("quill class", default("QuillWalker/BP_PD_QuillTurret").get_editor_property("quill_vfx"))
for path in ("Crawler/BP_PD_Crawler", "Ram/BP_PD_Ram"):
    bp = unreal.load_asset(HOME + path)
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        part = BFL.get_object_for_blueprint(BFL.get_data(handle), bp)
        if isinstance(part, unreal.ChildActorComponent):
            template = part.get_editor_property("child_actor_template")
            print("PDPLAY slot", path, part.get_name(), part.get_editor_property("child_actor_class"), template)
            if isinstance(template, unreal.PDStingWeapon):
                show(path + " slot", template.get_editor_property("stab_vfx"))
        if isinstance(part, unreal.PDRamDrillComponent):
            show(path + " drill", part.get_editor_property("drill_vfx"))
print("PDPLAY physmat", default("Crawler/BP_PD_Crawler").get_editor_property("physical_material_override"), default("Ram/BP_PD_Ram").get_editor_property("hit_surface"))
print("PDPLAY_DONE step=read errors=0")
