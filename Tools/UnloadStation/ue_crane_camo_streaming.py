# Texture density data for the crane camo instances (ue_panther_camo_cranes.py). Instances made by script have none, and
# the game then loads their textures far too small (blurry camo). Run again after every ue_panther_camo_cranes.py run.
#   UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -AllowCommandletRendering -unattended
# (with a GPU, no -nullrhi). Saves only the crane instances.
import unreal

FOLDER = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerEco/OpelBlitz_Ref/UnloadCrane/'
NAMES = ['MI_CraneCamo_Plain', 'MI_CraneCamo_LuffPedestal', 'MI_CraneTeam_Turret', 'MI_CraneTeam_Boom2',
         'MI_CraneTeam_LuffHouse', 'MI_CraneTeam_LuffJib', 'MI_CraneTeam_DepotFrame']


def log(msg):
    unreal.log_warning('RTS_CRANE_STREAM %s' % msg)


def entries(instance):
    try:
        return [(str(e.get_editor_property('texture_name')), round(e.get_editor_property('sampling_scale'), 3))
                for e in instance.get_editor_property('texture_streaming_data')]
    except Exception as error:  # not exposed in every engine build
        return 'unreadable: %s' % str(error)[:80]


instances = [unreal.load_asset(FOLDER + name) for name in NAMES]
assert all(instances)
unreal.SystemLibrary.execute_console_command(None, 'BuildMaterialTextureStreamingData')
for instance in instances:
    instance.modify(True)
    log('%s saved=%s %s' % (instance.get_name(), unreal.EditorAssetLibrary.save_loaded_asset(instance, False), entries(instance)))
log('DONE')
