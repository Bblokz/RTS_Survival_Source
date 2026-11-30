"""Read-only probe: template map layout + UECP graph docs for the sound-range test map."""
import json
import unreal
OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/probe_map.txt'
L = []
def log(*a): L.append(' '.join(str(x) for x in a))
for a in ['synthesize_graph', 'override_function', 'add_variable', 'add_event_node', 'add_custom_event']:
    try:
        log('DOC', a, unreal.UECPScriptBridge.action_docs('blueprint', a)[:6000])
    except Exception as e:
        log('DOC', a, 'ERR', e)
log('SEARCH', unreal.UECPScriptBridge.search_actions('begin play event node blueprint')[:3000])
for m in ['/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall', '/Game/RTS_Survival/Maps/UnitTests/UT_Turrets']:
    w = unreal.EditorLoadingAndSavingUtils.load_map(m)
    actors = unreal.EditorLevelLibrary.get_all_level_actors()
    counts = {}
    for a in actors:
        c = a.get_class().get_name(); counts[c] = counts.get(c, 0) + 1
    log('MAP', m, len(actors), json.dumps(counts))
    for a in actors:
        c = a.get_class().get_name()
        if any(k in c for k in ('Landscape', 'PlayerStart', 'Camera', 'Tank', 'Squad', 'Turret', 'Vehicle', 'GameMode', 'Mission', 'Infantry', 'Ger_', 'Rus_', 'FOW', 'Fog', 'NavMesh')):
            b = a.get_actor_bounds(False)
            extra = ''
            for prop in ('owning_player', 'OwningPlayer', 'player_owner'):
                try:
                    extra += ' %s=%s' % (prop, a.get_editor_property(prop))
                except Exception:
                    pass
            log('  ', c, a.get_actor_label(), a.get_actor_location(), 'ext', b[1], extra)
    ws = w.get_world_settings() if w else None
    if ws: log('  gamemode', ws.get_editor_property('default_game_mode'))
open(OUT, 'w', encoding='utf-8').write('\n'.join(L))
print('LR_PROBE_MAP done')
