"""Throwaway-editor test of the map ambience (URTSAmbienceSubsystem). Never run in the shared editor:
  UnrealEditor.exe RTS_Survival.uproject
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -LogCmds="LogRTSAmbience Verbose" -unattended -nosplash
    -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=<log>

Starts PIE and walks through the steps in STEPS; the AMBTEST and LogRTSAmbience lines in the log are the result:
  1. Desert type from the settings: bed starts in the Ambience class, forced loose sound, forced and natural hand-over.
  2. A playlist built here (2 bed tracks, 2 one-shot groups on a 1-2 s clock): order 1 -> 2 -> 1, loose sounds.
  3. Ambience class volume 0: the bed must retry every few seconds, not race through the playlist; back at 1 it plays.
  4. Game paused: the track clock stands still. Stop: nothing runs.
  5. The settings widget has the Ambience slider bound.
"""
import unreal

SOUND_CLASS = '/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience'
SOUND_MIX = '/Game/RTS_Survival/Sounds/Settings/RTSSoundMix'
BED_A = '/Game/RTS_Survival/Sounds/Ambient/DesertWind20Sec'
ONE_SHOTS = ['/Game/RTS_Survival/Sounds/Environment/Animals/Crow1_Cue',
             '/Game/RTS_Survival/Sounds/Environment/Animals/Crow2_Cue']
TEST_FOLDER = '/Game/Developers/AmbienceTest'
SETTINGS_WIDGET = '/Game/RTS_Survival/Blueprints/GameUI/EscapeMenu/BP_W_EscapeMenuSettings.BP_W_EscapeMenuSettings_C'
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'step': 0, 'keep': []}


def log(message):
    unreal.log('AMBTEST ' + str(message))


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def run(command):
    log('exec ' + command)
    unreal.SystemLibrary.execute_console_command(game_world(), command)


def state(label):
    log('--- state: ' + label)
    run('RTS.Audio.Ambience')


def find_second_bed():
    """A non-looping wave of 6-14 s to be the second playlist track."""
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    for data in registry.get_assets_by_path('/Game/RTS_Survival/Sounds', recursive=True):
        if str(data.asset_class_path.asset_name) != 'SoundWave':
            continue
        duration = data.get_tag_value('Duration')
        if duration is None or not 6.0 <= float(duration) <= 14.0:
            continue
        wave = data.get_asset()
        if wave is not None and not wave.get_editor_property('looping'):
            return wave
    return None


def start_playlist():
    # Made in memory and never saved: the console command finds it by path, and the unattended editor quits without
    # saving it.
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', unreal.RTSAmbienceDataAsset)
    data = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        'DA_Ambience_Test', TEST_FOLDER, unreal.RTSAmbienceDataAsset, factory)
    second = find_second_bed()
    log('second bed track: %s (%.1f s)' % (second.get_name() if second else None,
                                          second.get_editor_property('duration') if second else 0.0))
    data.set_editor_property('bed_tracks', [unreal.load_asset(BED_A), None, second])
    data.set_editor_property('bed_crossfade_seconds', 3.0)
    data.set_editor_property('bed_fade_in_seconds', 1.0)
    groups = []
    for index, path in enumerate(ONE_SHOTS):
        group = unreal.RTSAmbienceOneShotGroup()
        group.set_editor_property('group_name', 'TestGroup%d' % index)
        group.set_editor_property('sounds', [unreal.load_asset(sound) for sound in ONE_SHOTS])
        group.set_editor_property('seconds_between_sounds', unreal.FloatInterval(1.0, 2.0))
        groups.append(group)
    data.set_editor_property('one_shot_groups', groups)
    data.set_editor_property('max_simultaneous_one_shots', 1)
    S['keep'].append(data)
    run('RTS.Audio.Ambience %s/DA_Ambience_Test.DA_Ambience_Test' % TEST_FOLDER)


def set_class_volume(volume):
    log('ambience class volume -> %.1f' % volume)
    world = game_world()
    mix = unreal.load_asset(SOUND_MIX)
    unreal.GameplayStatics.set_sound_mix_class_override(world, mix, unreal.load_asset(SOUND_CLASS), volume, 1.0, 0.0,
                                                        True)
    unreal.GameplayStatics.push_sound_mix_modifier(world, mix)


def check_settings_widget():
    world = game_world()
    widget_class = unreal.load_object(None, SETTINGS_WIDGET)
    controller = unreal.GameplayStatics.get_player_controller(world, 0)
    widget = unreal.WidgetBlueprintLibrary.create(world, widget_class, controller)
    for name in ('m_slider_ambience_volume', 'm_text_ambience_volume_label', 'm_slider_ui_volume',
                 'm_text_ui_volume_label'):
        try:
            bound = widget.get_editor_property(name)
            log('settings widget %s = %s' % (name, bound.get_name() if bound else None))
        except Exception as error:  # noqa: BLE001
            log('settings widget %s unreadable: %r' % (name, error))


def pause(paused):
    log('game paused -> %s' % paused)
    unreal.GameplayStatics.set_game_paused(game_world(), paused)


# (seconds after the previous step, action)
STEPS = [
    (0.0, lambda: run('RTS.Audio.Ambience Desert')),
    (2.0, lambda: state('desert bed fading in: activePlaying=1 bedVoices=1 soundClass=RTS_SClass_Ambience')),
    (0.0, lambda: run('RTS.Audio.AmbienceOneShot 0')),
    (0.5, lambda: state('loose sound: oneShotsPlaying=1')),
    (1.0, lambda: run('RTS.Audio.AmbienceNextTrack')),
    (1.0, lambda: state('forced crossfade into itself: bedVoices=2')),
    (7.0, lambda: state('crossfade over: bedVoices=1; the next one comes by itself 14.5 s after the last')),
    (8.5, lambda: state('natural hand-over happened: trackSeconds small, a second Bed track line without a command')),
    (0.0, start_playlist),
    (2.0, lambda: state('playlist: track 1/2')),
    (4.0, lambda: run('RTS.Audio.AmbienceNextTrack')),
    (4.0, lambda: state('playlist: track 2/2, crossfade over')),
    (0.0, lambda: run('RTS.Audio.AmbienceNextTrack')),
    (4.0, lambda: state('playlist wrapped: track 1/2')),
    (0.0, lambda: set_class_volume(0.0)),
    (0.0, lambda: run('RTS.Audio.AmbienceNextTrack')),
    (12.0, lambda: state('muted for 12 s: at most one hand-over, then a retry every ~3.5 s; no racing through the playlist')),
    (0.0, lambda: set_class_volume(1.0)),
    (5.0, lambda: state('volume back: activePlaying=1')),
    (0.0, lambda: pause(True)),
    (0.5, lambda: state('paused: note trackSeconds')),
    (3.0, lambda: state('still paused: trackSeconds unchanged')),
    (0.0, lambda: pause(False)),
    (1.0, lambda: run('RTS.Audio.Ambience Stop')),
    (4.0, lambda: state('stopped: running=0 bedVoices=0')),
    (0.0, check_settings_widget),
    (1.0, lambda: log('done')),
]


def tick(delta):
    S['t'] += delta
    phase = S['phase']
    try:
        if phase == 'wait_load' and S['t'] > 15.0:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            if game_world() is not None and S['t'] - S['mark'] > 10.0:
                unreal.GameplayStatics.set_game_paused(game_world(), False)
                S['phase'], S['mark'] = 'steps', S['t']
            elif S['t'] - S['mark'] > 120.0:
                log('pie never started')
                S['phase'] = 'quit'
        elif phase == 'steps':
            if S['step'] >= len(STEPS):
                S['phase'] = 'quit'
            elif S['t'] - S['mark'] >= STEPS[S['step']][0]:
                action = STEPS[S['step']][1]
                S['step'] += 1
                S['mark'] = S['t']
                try:
                    action()
                except Exception as error:  # noqa: BLE001 - a failed step is reported, the rest still runs
                    log('step %d error %r' % (S['step'], error))
        elif phase == 'quit':
            S['phase'] = 'done'
            unreal.SystemLibrary.quit_editor()
    except Exception as error:  # noqa: BLE001 - any failure ends the run
        log('error %r' % error)
        S['phase'] = 'quit'


unreal.register_slate_post_tick_callback(tick)
