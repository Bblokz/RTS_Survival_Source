"""Headless one-shot editor job (2026-12-02, owner): Berlin's last rail wave heavy tank + first Sturmovik take-off shot.

1. DA_Berlin_ResponseForce.LastWaveTank: the last wave's train brings one extra tank, exact class per difficulty:
   Hard = Rus_Vehicle_IS-1_Soviet (HEAT shells + HEAT skirts), Brutal and Ironman = Rus_Vehicle_IS-2_Soviet;
   New To RTS / Normal none. Flatcar mesh SM_CargoTank_IS2, minimap marker EnemyBoss.
2. DA_Berlin_SturmovikSorties.FirstTakeOffCinematic: hold-Space-skippable shot of the first Il-2 lifting off in front
   of the Reichstag ruin (DZ_Reichstag, 8100, -15500). Clock sequence LS_Berlin_SturmovikTakeOff = copy of the empty
   LS_Intro_HeavyWave.

Needs an editor DLL with FSovietCounterattackLastWaveTankSettings and FEnemyRunwayTakeOffCinematicSettings. Launch:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi -ExecutePythonScript=<this file>
    -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nosplash
Results: BERLIN_LASTTRAIN lines in the log; the editor quits when done.
"""
import unreal

DATA_FOLDER = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets'
RESPONSE_FORCE = DATA_FOLDER + '/DA_Berlin_ResponseForce'
SORTIES = DATA_FOLDER + '/DA_Berlin_SturmovikSorties'
SHOT_SEQUENCE = DATA_FOLDER + '/LS_Berlin_SturmovikTakeOff'
EMPTY_SEQUENCE = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/IntroMission/LS_Intro_HeavyWave'
IS_FOLDER = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/IS-1And-2'
IS1_SOVIET = IS_FOLDER + '/Rus_Vehicle_IS-1_Soviet.Rus_Vehicle_IS-1_Soviet_C'
IS2_SOVIET = IS_FOLDER + '/Rus_Vehicle_IS-2_Soviet.Rus_Vehicle_IS-2_Soviet_C'
IS_CARGO_MESH = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/IntroMission/CargoTrain/SM_CargoTank_IS2'

SHOT = {
    'enabled': True,
    'allow_skipping': True,
    'shot_seconds': 9.0,
    'open_distance_before_lift_off': 6000.0,
    'backdrop_location': unreal.Vector(8100.0, -15500.0, 1200.0),
    'backdrop_look_weight': 0.3,
    'camera_side_distance': 5000.0,
    'camera_back_distance': 3000.0,
    'camera_height': 1500.0,
    'camera_drift_distance': 1500.0,
    'field_of_view': 60.0,
    'reveal_radius': 9000.0,
}


def log(text):
    unreal.log_warning('BERLIN_LASTTRAIN ' + text)


def apply_last_wave_tank():
    data = unreal.load_asset(RESPONSE_FORCE)
    tank = data.get_editor_property('last_wave_tank')
    tank.set_editor_property('hard_tank_class', unreal.load_class(None, IS1_SOVIET))
    tank.set_editor_property('brutal_tank_class', unreal.load_class(None, IS2_SOVIET))
    tank.set_editor_property('ironman_tank_class', unreal.load_class(None, IS2_SOVIET))
    tank.set_editor_property('cargo_mesh', unreal.load_asset(IS_CARGO_MESH))
    tank.set_editor_property('marker_icon', unreal.MinimapIconType.ENEMY_BOSS)
    data.set_editor_property('last_wave_tank', tank)
    back = data.get_editor_property('last_wave_tank')
    for key in ('new_to_rts_tank_class', 'normal_tank_class', 'hard_tank_class', 'brutal_tank_class',
                'ironman_tank_class', 'cargo_mesh', 'marker_icon'):
        log(f'LastWaveTank.{key} = {back.get_editor_property(key)}')
    data.modify()
    log(f'ResponseForce saved={unreal.EditorAssetLibrary.save_loaded_asset(data, False)}')


def get_shot_sequence():
    if not unreal.EditorAssetLibrary.does_asset_exist(SHOT_SEQUENCE):
        unreal.EditorAssetLibrary.duplicate_asset(EMPTY_SEQUENCE, SHOT_SEQUENCE)
        log(f'sequence copied saved={unreal.EditorAssetLibrary.save_asset(SHOT_SEQUENCE, False)}')
    return unreal.load_asset(SHOT_SEQUENCE)


def apply_take_off_shot():
    data = unreal.load_asset(SORTIES)
    shot = data.get_editor_property('first_take_off_cinematic')
    for key, value in SHOT.items():
        shot.set_editor_property(key, value)
    shot.set_editor_property('sequence', get_shot_sequence())
    data.set_editor_property('first_take_off_cinematic', shot)
    back = data.get_editor_property('first_take_off_cinematic')
    for key in list(SHOT) + ['sequence']:
        log(f'FirstTakeOffCinematic.{key} = {back.get_editor_property(key)}')
    log(f'FirstSortieDelaySeconds = {data.get_editor_property("first_sortie_delay_seconds")}')
    data.modify()
    log(f'Sorties saved={unreal.EditorAssetLibrary.save_loaded_asset(data, False)}')


def main():
    for step in (apply_last_wave_tank, apply_take_off_shot):
        try:
            step()
        except Exception as error:  # noqa
            log(f'ERROR in {step.__name__}: {error!r}')
    log('done')
    unreal.SystemLibrary.quit_editor()


main()
