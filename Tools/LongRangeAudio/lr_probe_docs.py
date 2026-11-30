import unreal, json
out = {}
for q in ['sound cue node', 'connect sound nodes', 'sound cue', 'disconnect sound node', 'remove sound node', 'attenuation']:
    try:
        out['search:' + q] = unreal.UECPScriptBridge.search_actions(q)
    except Exception as e:
        out['search:' + q] = str(e)
for a in ['add_sound_node', 'connect_sound_nodes', 'set_sound_node_property', 'get_sound_cue_graph', 'disconnect_sound_nodes', 'remove_sound_node', 'delete_sound_node', 'build_sound_cue_from_spec']:
    for cat in ['audio', 'sound', 'asset_management']:
        try:
            d = unreal.UECPScriptBridge.action_docs(cat, a)
            if d and 'not found' not in d.lower()[:200]:
                out['doc:' + cat + ':' + a] = d
                break
        except Exception as e:
            pass
open('D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/uecp_docs.json', 'w').write(json.dumps(out, indent=1))
print('LR_PROBE done', len(out))
