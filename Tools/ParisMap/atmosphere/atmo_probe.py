"""Read only: the sound settings of the fires on the test map as saved, and the flame system as text (Saved/Paris/atmo/flames_t3d.txt).   bash run_cmdlet.sh <this file> probe"""
import unreal

HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/"


def log(*a):
    unreal.log_warning("PARATMO " + " ".join(str(x) for x in a))


def sound_of(c):
    s = c.get_editor_property("attenuation_settings")
    return "%s pitch %.2f volume %.2f %s start %s" % (s.get_name() if s else None, c.get_editor_property("pitch_multiplier"), c.get_editor_property("volume_multiplier"),
                                                     [q.get_name() for q in c.get_editor_property("concurrency_set")], c.get_editor_property("auto_activate"))


for path in ("/Game/RTS_Survival/SpecialEffects/Fire/N_RTS_Fire05_DitherAA", HOME + "NS_ParisAtmo_Flames"):
    t = unreal.AssetExportTask()
    t.object, t.filename = unreal.load_asset(path), "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/%s.t3d.txt" % path.rsplit("/", 1)[1]
    t.automated, t.prompt, t.replace_identical = True, False, True
    t.exporter = unreal.ObjectExporterT3D()
    log("export", path, unreal.Exporter.run_asset_export_task(t), list(t.errors))
cls = unreal.EditorAssetLibrary.load_blueprint_class(HOME + "BP_PAR_ATMO_Fire")
unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/COOP/TMP_ParisAtmo")
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if a.get_class() == cls:
        for c in a.get_components_by_class(unreal.AudioComponent):
            log("sound", a.get_actor_label(), sound_of(c))
        for c in a.get_components_by_class(unreal.NiagaraComponent):
            log("flame", a.get_actor_label(), c.get_editor_property("relative_scale3d"))
        for c in a.get_components_by_class(unreal.PointLightComponent):
            log("light", a.get_actor_label(), c.get_editor_property("intensity"), c.get_editor_property("attenuation_radius"), c.get_editor_property("light_function_material"))
log("DONE")
