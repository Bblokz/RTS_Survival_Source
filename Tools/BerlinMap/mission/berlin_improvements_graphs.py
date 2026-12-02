"""Berlin improvements 2026-12-02 (owner list): stage graph changes, in the layout_eventgraphs.py style.

  pre   (no new C++ needed)
        - Mission_Berlin_Arrival: 30 s (BunkerIntelDelaySeconds) after the opening camera tour ends (played or
          skipped), show the Capturable Bunkers info takeover. The wait outlives the stage's completion (the
          mission scheduler only needs the stage object, which Missions[] keeps alive).
        - Mission_Berlin_CellarPeople: the Burrowers' own line on the GermanScavengers portrait (speaker "Burrower"
          via the transcript row) right after the squad spawns; reinforcements ping 6 -> 10 s.
  post  (needs the rebuilt DLL: UMission_BerlinStayUndetected::RefreshPatrolObjectiveText, bHideObjectivePlate)
        - Mission_Berlin_StayUndetected: the "Prevent alarm" plate carries the patrol count, refreshed every
          PatrolTextSeconds.
        - Mission_Berlin_Patrols: bHideObjectivePlate on the class default (the stage still spawns and counts the
          patrols, its own plate is gone).
  lines (after Berlin_Burrowers_Join is imported)
        - CellarPeople.BurrowerJoinLine default.

Usage: python berlin_improvements_graphs.py <port> pre|post|lines
"""
import sys

import layout_eventgraphs as L
from uecp_client import action, call

BASE = L.BASE
ARRIVAL = BASE + 'Mission_Berlin_Arrival'
CELLAR = BASE + 'Mission_Berlin_CellarPeople'
STAY = BASE + 'Mission_Berlin_StayUndetected'
PATROLS = BASE + 'Mission_Berlin_Patrols'
BURROWER_LINE = ('/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Berlin/'
                 'Berlin_Burrowers_Join.Berlin_Burrowers_Join')
BUNKER_TAKEOVER = 'fn.AsyncShowCapturableBunkersTakeover.ShowCapturableBunkersTakeover'
PING_SECONDS = 10


def show(label, result):
    if isinstance(result, dict):
        print(label, {k: result.get(k) for k in ('ok', 'error', 'message', 'error_count', 'nodes', 'connections')
                      if k in result})
        if not result.get('ok', True):
            print('   ', str(result)[:900])
    else:
        print(label, str(result)[:400])


def arrival():
    g = L.arrival()
    # Third row: after the tour line and the HQ watch, wait, then the capturable bunker intel.
    _, row_y = g.pos['evTourDone']
    x = g.pos['callTryHQ'][0] + L.width('fn.Self.TryWatchPlayerHQ') + L.GAP
    g.row([('schedBunker', 'fn.MissionBase.ScheduleSingleCallback', None),
           ('evBunkerDue', 'ev.CustomEvent', {'custom_name': 'OnBunkerIntelDue', 'no_chain': True}),
           ('bunkerIntel', BUNKER_TAKEOVER, None)], x=x, y=row_y)
    g.wire('callTryHQ.then', 'schedBunker.execute')
    g.wire('evBunkerDue.OutputDelegate', 'schedBunker.Callback')
    g.getters('schedBunker', [('getBunkerSecs', L.var('BunkerIntelDelaySeconds'), 'DelaySeconds',
                               'BunkerIntelDelaySeconds')])
    g.comment('30 s after the opening (owner 2026-12-02): capturable bunker intel (pauses; the stay-quiet line is '
              '16 s, so it has ended)', ['schedBunker', 'getBunkerSecs', 'evBunkerDue', 'bunkerIntel'])
    return g


def cellar_people():
    g = L.Graph()
    g.row([('evStart', 'ev.BP_OnMissionStart', None), ('play', 'fn.Self.PlayAdvisorLine', None),
           ('reveal', 'fn.Self.RevealDetectionZones', None), ('give', 'fn.Self.GiveBurrowerSquad', None),
           ('playBurrower', 'fn.Self.PlayBurrowerLine', None),
           ('sched', 'fn.MissionBase.ScheduleSingleCallback', None),
           ('evDone', 'ev.CustomEvent', {'custom_name': 'OnContactDone', 'no_chain': True}),
           ('complete', 'fn.MissionBase.OnMissionComplete', None)])
    g.getters('play', [('getLine', L.var('CellarLine'), 'Line', 'CellarLine')])
    g.getters('playBurrower', [('getBurrowerLine', L.var('BurrowerJoinLine'), 'Line', 'BurrowerJoinLine')])
    g.getters('sched', [('getDelay', L.var('CompleteDelaySeconds'), 'DelaySeconds', 'CompleteDelaySeconds')])
    g.wire('evDone.OutputDelegate', 'sched.Callback')
    g.end_row()
    g.comment('Contact with the Burrowers: advisor line (if recorded), detection zones on the minimap, one Burrower '
              'squad + reinforcements ping, the Burrower\'s own line, complete',
              ['evStart', 'play', 'getLine', 'reveal', 'give', 'playBurrower', 'getBurrowerLine', 'sched', 'getDelay',
               'evDone', 'complete'])
    return g


def stay_undetected():
    g = L.stay_undetected()
    _, row_y = g.pos['evStart']
    x = g.pos['fallback'][0] + L.width('fn.Self.StartEnemyFallback') + L.GAP
    g.row([('refreshText', 'fn.Mission_BerlinStayUndetected.RefreshPatrolObjectiveText', None),
           ('schedText', 'fn.MissionBase.ScheduleRepeatedCallback', None),
           ('evTextTick', 'ev.CustomEvent', {'custom_name': 'OnPatrolTextTick', 'no_chain': True}),
           ('refreshTick', 'fn.Mission_BerlinStayUndetected.RefreshPatrolObjectiveText', None)], x=x, y=row_y)
    g.wire('fallback.then', 'refreshText.execute')
    g.wire('evTextTick.OutputDelegate', 'schedText.Callback')
    for pin, value in (('TotalCalls', 1), ('InitialDelaySeconds', 1), ('bFireBeforeFirstInterval', False),
                       ('bRepeatForever', True)):
        g.default('schedText', pin, value)
    g.getters('schedText', [('getTextSecs', L.var('PatrolTextSeconds'), 'IntervalSeconds', 'PatrolTextSeconds')])
    g.comment('The plate also carries the early patrols (owner 2026-12-02: "Soviet patrols" merged in): units left, '
              'refreshed every PatrolTextSeconds', ['refreshText', 'schedText', 'getTextSecs', 'evTextTick',
                                                    'refreshTick'])
    return g


PLAY_BURROWER = {
    'function': 'PlayBurrowerLine',
    'inputs': [{'name': 'Line', 'type': 'object:SoundBase'}],
    'body': [{'op': 'is_valid', 'value': '$Line', 'then': [
        {'op': 'call', 'func': 'Self.PlayPortrait', 'args': {'PortraitType': 'GermanScavengers', 'VoiceLine': '$Line'}}]}],
}


def build_event_graph(port, path, g):
    show(path.split('/')[-1] + ' event graph', action(port, 'build_blueprint_graph', {
        'blueprint_path': path, 'graph_name': 'EventGraph', 'clear_before_build': True, 'clear_force': True,
        'nodes': g.nodes, 'connections': g.connections, 'defaults': g.defaults, 'comments': g.comments}))
    compiled = action(port, 'compile_blueprint', {'blueprint_path': path})
    show('   compile', compiled)


def set_ping_seconds(port):
    snap = action(port, 'get_graph_snapshot', {'blueprint_path': CELLAR, 'graph_name': 'GiveBurrowerSquad',
                                               'view': 'compact', 'include_hashes': True,
                                               'include_unconnected_pins': True})
    ping = next(n for n in snap['nodes'] if n.get('detail', {}).get('function') == 'ShowReinforcementsOnMiniMap')
    show('ping seconds', action(port, 'apply_graph_patch', {
        'blueprint_path': CELLAR, 'graph_name': 'GiveBurrowerSquad',
        'patch': [{'op': 'set_default', 'node_id': ping['id'], 'pin_name': 'DurationSeconds',
                   'value': str(PING_SECONDS), 'expected_hash': ping['content_hash']}]}))


def save(port, paths):
    code = 'import unreal\n' + ''.join(
        f'print("{p}", unreal.EditorAssetLibrary.save_asset("{p}", only_if_is_dirty=False))\n' for p in paths)
    show('save', call(port, 'execute_python', {'code': code, 'description': 'save Berlin stages'}))


def pre(port):
    show('var BunkerIntelDelaySeconds', action(port, 'add_variable', {
        'blueprint_path': ARRIVAL, 'variable_name': 'BunkerIntelDelaySeconds', 'variable_type': 'int',
        'default_value': '30', 'instance_editable': True, 'category': 'Berlin|Timing',
        'tooltip': 'Seconds after the opening camera tour (played or skipped) before the capturable bunker intel.'}))
    show('compile arrival vars', action(port, 'compile_blueprint', {'blueprint_path': ARRIVAL}))
    build_event_graph(port, ARRIVAL, arrival())

    show('var BurrowerJoinLine', action(port, 'add_variable', {
        'blueprint_path': CELLAR, 'variable_name': 'BurrowerJoinLine', 'variable_type': 'object:SoundBase',
        'instance_editable': True, 'category': 'Berlin|Lines',
        'tooltip': 'A Burrower speaks when the squad joins (GermanScavengers portrait, speaker "Burrower").'}))
    show('compile cellar vars', action(port, 'compile_blueprint', {'blueprint_path': CELLAR}))
    show('PlayBurrowerLine', action(port, 'synthesize_graph', dict(PLAY_BURROWER, blueprint=CELLAR)))
    show('compile cellar funcs', action(port, 'compile_blueprint', {'blueprint_path': CELLAR}))
    set_ping_seconds(port)
    build_event_graph(port, CELLAR, cellar_people())
    save(port, [ARRIVAL, CELLAR])


def post(port):
    show('var PatrolTextSeconds', action(port, 'add_variable', {
        'blueprint_path': STAY, 'variable_name': 'PatrolTextSeconds', 'variable_type': 'int', 'default_value': '2',
        'instance_editable': True, 'category': 'Berlin|Timing',
        'tooltip': 'Seconds between refreshes of the patrol count on the Prevent alarm plate.'}))
    show('compile stay vars', action(port, 'compile_blueprint', {'blueprint_path': STAY}))
    build_event_graph(port, STAY, stay_undetected())
    code = (f'import unreal\nbp = unreal.load_asset("{PATROLS}")\ncdo = unreal.get_default_object(bp.generated_class())\n'
            f'cdo.set_editor_property("hide_objective_plate", True)\n'
            f'print("hide", cdo.get_editor_property("hide_objective_plate"))\n'
            f'unreal.BlueprintEditorLibrary.compile_blueprint(bp)\n')
    show('patrols hide plate', call(port, 'execute_python', {'code': code, 'description': 'hide patrol plate'}))
    save(port, [STAY, PATROLS])


def lines(port):
    show('BurrowerJoinLine default', action(port, 'set_blueprint_variable_default', {
        'blueprint_path': CELLAR, 'variable_name': 'BurrowerJoinLine', 'default_value': BURROWER_LINE}))
    show('compile cellar', action(port, 'compile_blueprint', {'blueprint_path': CELLAR}))
    save(port, [CELLAR])


if __name__ == '__main__':
    {'pre': pre, 'post': post, 'lines': lines}[sys.argv[2]](int(sys.argv[1]))
