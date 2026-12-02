"""Berlin alarm rework (owner 2026-11-30, BerlinMissionScripting.md section 17). Run in my own UECP editor on the new
DLL, then re-lay the event graphs with layout_eventgraphs.py:

  Mission_Berlin_ResponseForce  PlayAlarmCinematic: a short skippable camera tour of the Reichstag alarm (the siren is
                                already going, C++), the Mosin runner line over the first shot. Variables
                                AlarmCinematicLine, AlarmTag, AlarmFallbackLocation, ReichstagFocus, AlarmLocation.
  Mission_Berlin_ResponseForce  also ReichstagWaves (DA_Berlin_ReichstagWaves) + StartReichstagWaves: the Reichstag
                                attack waves start with the alarm, never before (owner 2026-11-30, second pass).
  Mission_Berlin_Arrival        --move-waves removes the first pass's ReichstagWaves + StartReichstagWaves from it.
  Mission_Berlin_StayUndetected plate "Prevent alarm" on the class default (the map instance is set by
                                berlin_alarm_map.py).

Usage: python build_alarm_stage.py <port>
"""
import sys

from uecp_client import action

BASE = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/'
RESPONSE = BASE + 'Mission_Berlin_ResponseForce'
ARRIVAL = BASE + 'Mission_Berlin_Arrival'
STAY = BASE + 'Mission_Berlin_StayUndetected'
RUNNER_LINE = ('/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Berlin/'
               'Berlin_Alarm_RunnerArrived.Berlin_Alarm_RunnerArrived')
WAVES = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_ReichstagWaves.DA_Berlin_ReichstagWaves'
MANAGER = {'op': 'call', 'func': 'Self.GetMissionManagerChecked'}

PLATE_TITLE = 'Prevent alarm'
PLATE_TEXT = 'Prevent any Soviet unit from reaching the alarm at the Reichstag base.'

RESPONSE_VARIABLES = [
    {'variable_name': 'AlarmCinematicLine', 'variable_type': 'object:SoundBase', 'instance_editable': True,
     'category': 'Berlin|Alarm cinematic',
     'tooltip': 'Soviet radio over the first shot of the alarm cinematic (Berlin_Alarm_RunnerArrived).'},
    {'variable_name': 'AlarmTag', 'variable_type': 'name', 'default_value': 'BerlinReichstagAlarm',
     'instance_editable': True, 'category': 'Berlin|Alarm cinematic',
     'tooltip': 'Tag of the alarm megaphone at the Reichstag forecourt; the first shot looks at it.'},
    {'variable_name': 'AlarmFallbackLocation', 'variable_type': 'vector', 'default_value': '(X=3300,Y=-15400,Z=0)',
     'instance_editable': True, 'category': 'Berlin|Alarm cinematic',
     'tooltip': 'Where the first shot looks when no actor carries AlarmTag (megaphone destroyed or removed).'},
    {'variable_name': 'ReichstagFocus', 'variable_type': 'vector', 'default_value': '(X=7600,Y=-16000,Z=0)',
     'instance_editable': True, 'category': 'Berlin|Alarm cinematic',
     'tooltip': 'Middle of the Reichstag base for the second shot (the base turning out).'},
    {'variable_name': 'AlarmLocation', 'variable_type': 'vector', 'category': 'Berlin|State'},
]


def shot(name, focus_start, focus_end, yaw_start, yaw_end, pitch, arm_start, arm_end, seconds, reveal, title,
         subtitle, line=None):
    fields = {'FocusStart': focus_start, 'FocusEnd': focus_end, 'YawStart': yaw_start, 'YawEnd': yaw_end,
              'PitchStart': pitch, 'PitchEnd': pitch, 'ArmLengthStart': arm_start, 'ArmLengthEnd': arm_end,
              'Seconds': seconds, 'BlendInSeconds': 1.25, 'RevealRadius': reveal,
              'Title': {'op': 'format_text', 'format': title}, 'Subtitle': {'op': 'format_text', 'format': subtitle}}
    if line:
        fields.update({'VoiceLine': line, 'VoiceLinePortrait': 'SovietMosin', 'VoiceLineDelaySeconds': 0.4})
    return {'op': 'make_struct', 'struct': 'MissionCameraTourShot', 'as': name, 'fields': fields}


# The start camera looks west (yaw -90); the tour keeps that heading so the player is not turned around.
PLAY_ALARM_CINEMATIC = {
    'function': 'PlayAlarmCinematic',
    'body': [
        {'op': 'set_var', 'var': 'AlarmLocation', 'value': '$AlarmFallbackLocation'},
        {'op': 'call', 'func': 'GameplayStatics.GetAllActorsWithTag',
         'args': {'WorldContextObject': MANAGER, 'Tag': '$AlarmTag'}, 'as': 'Alarms'},
        {'op': 'branch', 'condition': '=len($Alarms) > 0', 'then': [
            {'op': 'call', 'func': 'Actor.K2_GetActorLocation', 'target': '=$Alarms[0]', 'as': 'FoundLocation'},
            {'op': 'set_var', 'var': 'AlarmLocation', 'value': '$FoundLocation'}]},
        # 1: push in on the siren pole while the runner shouts (the shot stretches to fit the line).
        shot('SirenShot', '=$AlarmLocation + MakeVector(-1800, 2200, 0)', '$AlarmLocation', -105, -85, 12,
             5200, 3200, 6.5, 4500, 'Alarm at the Reichstag', 'A Soviet unit reached the alarm', '$AlarmCinematicLine'),
        # 2: pull back over the base turning out.
        shot('BaseShot', '$ReichstagFocus', '=$ReichstagFocus + MakeVector(0, 2500, 0)', -80, -55, 18,
             6000, 7500, 5.0, 6500, 'The Shield base is on alert', 'Every Soviet patrol now heads for our base'),
        {'op': 'make_array', 'as': 'Shots', 'items': ['$SirenShot', '$BaseShot']},
        {'op': 'make_struct', 'struct': 'MissionCameraTourSettings', 'as': 'TourSettings',
         'fields': {'bAllowSkipping': True, 'ReturnSeconds': 1.25}},
        {'op': 'call', 'func': 'Self.PlayCameraTour', 'args': {'Shots': '$Shots', 'Settings': '$TourSettings',
                                                                'ID': 2}},
    ],
}

START_WAVES = {
    'function': 'StartReichstagWaves',
    'body': [
        {'op': 'call', 'func': 'Self.GetGameDifficulty', 'as': 'Difficulty'},
        {'op': 'call', 'func': 'BerlinReichstagWaveData.StartReichstagAttackWaves',
         'args': {'WorldContextObject': MANAGER, 'WaveData': '$ReichstagWaves',
                  'Difficulty': '$Difficulty.DifficultyLevel'}},
    ],
}


def report(label, result):
    if isinstance(result, dict):
        print(label, result.get('ok'), str(result.get('error', '') or '')[:600].encode('ascii', 'replace').decode())
    else:
        print(label, str(result)[:600])


def build_response_force(port):
    for item in RESPONSE_VARIABLES:
        report('var ' + item['variable_name'], action(port, 'add_variable', dict(item, blueprint_path=RESPONSE)))
    report('default AlarmCinematicLine', action(port, 'set_blueprint_variable_default', {
        'blueprint_path': RESPONSE, 'variable_name': 'AlarmCinematicLine', 'default_value': RUNNER_LINE}))
    report('PlayAlarmCinematic', action(port, 'synthesize_graph', dict(PLAY_ALARM_CINEMATIC, blueprint=RESPONSE)))


def build_waves_on(port, blueprint):
    report('var ReichstagWaves', action(port, 'add_variable', {
        'blueprint_path': blueprint, 'variable_name': 'ReichstagWaves',
        'variable_type': 'object:BerlinReichstagWaveData', 'instance_editable': True, 'category': 'Berlin|Forces',
        'tooltip': 'Attack waves the Reichstag sends at the HQ after the alarm while its factory stands (units per '
                   'difficulty, pace).'}))
    report('default ReichstagWaves', action(port, 'set_blueprint_variable_default', {
        'blueprint_path': blueprint, 'variable_name': 'ReichstagWaves', 'default_value': WAVES}))
    report('StartReichstagWaves', action(port, 'synthesize_graph', dict(START_WAVES, blueprint=blueprint)))


def set_stay_plate(port):
    code = f'''
import unreal
bp = unreal.load_asset("{STAY}")
cdo = unreal.get_default_object(bp.generated_class())
state = cdo.get_editor_property("mission_widget_state")
state.set_editor_property("mission_title", unreal.Text("{PLATE_TITLE}"))
state.set_editor_property("mission_description", unreal.Text("{PLATE_TEXT}"))
cdo.set_editor_property("mission_widget_state", state)
print("plate", cdo.get_editor_property("mission_widget_state"))
'''
    result = action(port, 'execute_python', {'code': code, 'description': 'Prevent alarm plate'})
    print('plate', str(result)[:400])


def main():
    port = int(sys.argv[1])
    if '--move-waves' in sys.argv:
        build_waves_on(port, RESPONSE)
        for bp in (RESPONSE, ARRIVAL):
            c = action(port, 'compile_blueprint', {'blueprint_path': bp})
            print('compile', bp.split('/')[-1], c.get('error_count') if isinstance(c, dict) else c)
        return
    build_response_force(port)
    build_waves_on(port, RESPONSE)
    set_stay_plate(port)
    for bp in (RESPONSE, ARRIVAL, STAY):
        c = action(port, 'compile_blueprint', {'blueprint_path': bp})
        print('compile', bp.split('/')[-1], c.get('error_count') if isinstance(c, dict) else c,
              str(c.get('errors', '') if isinstance(c, dict) else '')[:600])


if __name__ == '__main__':
    main()
