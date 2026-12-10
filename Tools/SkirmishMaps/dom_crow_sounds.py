# Puts the crow caws on BP_DOM_CrowRoost (SK_Domruine): Horror_SmallAmbient_Crow_1/_2 with Att_BerlinSpot.
# Headless only (needs a build that has FCrowRoostSounds):
#   UE_CMD_EXE=.../UnrealEditor-Win64-DebugGame-Cmd.exe sh Source/Tools/RadixitePools/run_headless.sh <this file> dom_crow_sounds
# Logs DOM_CROW_SOUNDS lines.
import unreal

BP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine/BP_DOM_CrowRoost"
SOUND_PATHS = [
    "/Game/RTS_Survival/Sounds/Ambience/Horror/Shorts/Horror_SmallAmbient_Crow_1",
    "/Game/RTS_Survival/Sounds/Ambience/Horror/Shorts/Horror_SmallAmbient_Crow_2",
]
ATTENUATION_PATH = "/Game/RTS_Survival/Sounds/Settings/Ambience/Att_BerlinSpot"


def log(message):
    unreal.log("DOM_CROW_SOUNDS " + message)


def main():
    sounds = [unreal.load_asset(path) for path in SOUND_PATHS]
    attenuation = unreal.load_asset(ATTENUATION_PATH)
    if not all(sounds) or not attenuation:
        log("FAIL missing asset sounds=%s attenuation=%s" % (sounds, attenuation))
        return
    generated_class = unreal.load_object(None, BP_PATH + ".BP_DOM_CrowRoost_C")
    if not generated_class:
        log("FAIL no generated class")
        return
    cdo = unreal.get_default_object(generated_class)
    settings = cdo.get_editor_property("sounds")
    settings.set_editor_property("scatter_sounds", sounds)
    settings.set_editor_property("attenuation", attenuation)
    cdo.set_editor_property("sounds", settings)
    saved = unreal.EditorAssetLibrary.save_asset(BP_PATH, only_if_is_dirty=False)
    check = unreal.get_default_object(generated_class).get_editor_property("sounds")
    log("saved=%s sounds=%s attenuation=%s cooldown=%.1f world_gap=%.1f" % (
        saved, [s.get_name() for s in check.get_editor_property("scatter_sounds")],
        check.get_editor_property("attenuation").get_name(),
        check.get_editor_property("roost_cooldown_seconds"), check.get_editor_property("world_min_gap_seconds")))


main()
