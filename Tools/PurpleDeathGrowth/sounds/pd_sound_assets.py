"""Imports the sounds of the Purple Death and fills the sound set (headless, can be run again; needs the class PurpleDeathSoundSet).

    sh Source/Tools/PurpleDeathGrowth/sounds/run.sh assets        (after python pd_sounds.py)
"""
import os

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
WAVES = ROOT + "Saved/Paris/living/pd_sound/audio/"
HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Sounds"
CLASSES = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/"
AMBIENCE, EFFECTS = CLASSES + "RTS_SClass_Ambience", CLASSES + "RTS_SClass_Weapons"       # the Ambience and the SFX slider
ASSETS, TOOLS = unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools()
ERRORS = []

# full volume within, then falling to silence over (cm), measured from the ground ear 6-15 m above the camera's point
ATT = {"Att_PD_Crawl": (900, 1700), "Att_PD_Nest": (1600, 3400), "Att_PD_Heart": (2600, 5400), "Att_PD_Single": (3000, 5000)}
VOICES = {"SC_PurpleDeath": 6, "SC_PurpleDeath_Beat": 2, "SC_PurpleDeath_Crawl": 2, "SC_PurpleDeath_Single": 2}
# entry of the set: wave, attenuation, voices, volume, height above the street, beats in the loop (0 = a plain sound)
SET = {
    "nest_beat": ("NestBeat", "Att_PD_Nest", "SC_PurpleDeath_Beat", 0.80, 170, 7),
    "heart_beat": ("HeartBeat", "Att_PD_Heart", "SC_PurpleDeath_Beat", 0.95, 500, 7),
    "warning": ("Warning", "Att_PD_Nest", "SC_PurpleDeath_Beat", 0.90, 60, 10),
    "crawl": ("Crawl", "Att_PD_Crawl", "SC_PurpleDeath_Crawl", 0.60, 30, 0),
    "nest_burst": ("NestBurst", "Att_PD_Single", "SC_PurpleDeath_Single", 1.00, 170, 0),
    "heart_burst": ("HeartBurst", "Att_PD_Single", "SC_PurpleDeath_Single", 1.00, 400, 0),
    "surge": ("Surge", "Att_PD_Single", "SC_PurpleDeath_Single", 0.85, 400, 0),
    "weak_spot_burst": ("WeakSpot", "Att_PD_Single", "SC_PurpleDeath_Single", 0.90, 110, 0),
    "nest_death": ("NestDeath", "Att_PD_Single", "SC_PurpleDeath_Single", 0.85, 170, 0),
    "heart_death": ("HeartDeath", "Att_PD_Single", "SC_PurpleDeath_Single", 0.95, 400, 0),
}


def log(*a):
    unreal.log("PDSND " + " ".join(str(x) for x in a))


def check(ok, what):
    if not ok:
        ERRORS.append(what)
        log("ERROR", what)
    return ok


def save(name):
    ok = ASSETS.save_asset(HOME + "/" + name, only_if_is_dirty=False)
    check(ok and os.path.exists((HOME + "/" + name).replace("/Game/", ROOT + "Content/") + ".uasset"), "save " + name)


def make(name, cls, factory):
    path = HOME + "/" + name
    return unreal.load_asset(path) if ASSETS.does_asset_exist(path) else TOOLS.create_asset(name, HOME, cls, factory)


def main():
    ASSETS.make_directory(HOME)
    for name, (inner, falloff) in ATT.items():
        asset = make(name, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
        s = asset.get_editor_property("attenuation")
        for k, v in dict(attenuate=True, spatialize=True, distance_algorithm=unreal.AttenuationDistanceModel.NATURAL_SOUND, attenuation_shape=unreal.AttenuationShape.SPHERE,
                         attenuation_shape_extents=unreal.Vector(inner, 0, 0), falloff_distance=float(falloff), d_b_attenuation_at_max=-40.0, falloff_mode=unreal.NaturalSoundFalloffMode.SILENT,
                         attenuate_with_lpf=True, lpf_radius_min=float(inner), lpf_radius_max=float(inner + falloff), lpf_frequency_at_min=20000.0, lpf_frequency_at_max=3000.0,
                         enable_listener_focus=False, enable_occlusion=False, enable_reverb_send=False).items():
            s.set_editor_property(k, v)
        asset.set_editor_property("attenuation", s)
        save(name)
    for name, count in VOICES.items():
        asset = make(name, unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
        s = asset.get_editor_property("concurrency")
        s.set_editor_property("max_count", count)
        s.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
        asset.set_editor_property("concurrency", s)
        save(name)
    cls = unreal.load_class(None, "/Script/RTS_Survival.PurpleDeathSoundSet")
    if not check(cls, "class PurpleDeathSoundSet is not in this build"):
        return
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    data = make("DA_PurpleDeathSounds", cls, factory)
    for entry, (wave, attenuation, voices, volume, height, beats) in SET.items():
        name = "S_PurpleDeath_" + wave
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = WAVES + name + ".wav", HOME, name
        task.automated, task.replace_existing, task.save = True, True, False
        TOOLS.import_asset_tasks([task])
        sound = unreal.load_asset(HOME + "/" + name)
        if not check(sound, "import " + name):
            continue
        loops = entry in ("nest_beat", "heart_beat", "warning", "crawl")
        for k, v in dict(looping=loops, attenuation_settings=unreal.load_asset(HOME + "/" + attenuation), sound_class_object=unreal.load_asset(AMBIENCE if loops else EFFECTS),
                         override_concurrency=False, virtualization_mode=unreal.VirtualizationMode.PLAY_WHEN_SILENT if loops else unreal.VirtualizationMode.DISABLED).items():
            sound.set_editor_property(k, v)
        sound.set_editor_property("concurrency_set", {unreal.load_asset(HOME + "/SC_PurpleDeath"), unreal.load_asset(HOME + "/" + voices)})
        save(name)
        s = data.get_editor_property(entry)
        for k, v in dict(sound=sound, volume=volume, height_cm=float(height)).items():
            s.set_editor_property(k, v)
        if beats:
            s.set_editor_property("beats", beats)
        data.set_editor_property(entry, s)
        back = data.get_editor_property(entry)
        check(back.get_editor_property("sound") == sound and abs(back.get_editor_property("volume") - volume) < 1e-4, "set entry " + entry)
        log(entry, name, "seconds", round(sound.get_editor_property("duration"), 4), "class", sound.get_editor_property("sound_class_object").get_name(),
            "range m", sum(ATT[attenuation]) / 100, "voices", len(sound.get_editor_property("concurrency_set")), "loops", sound.get_editor_property("looping"))
    save("DA_PurpleDeathSounds")
    settings = unreal.get_default_object(unreal.load_class(None, "/Script/RTS_Survival.PurpleDeathGrowthSettings"))
    log("settings name", settings.get_editor_property("sounds"))


main()
log("DONE errors:", len(ERRORS), ERRORS)
