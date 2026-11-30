"""Probe (read-only): skeleton + Make Weapon VFX node dump format for one weapon BP. Result: Saved/LongRangeAudio/probe_skel.json"""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/probe_skel.json'
BP = '/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/TigerI/Ger_Turret_Tiger_E'


def bridge(action, **p):
    return json.loads(unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(p)), strict=False)


R = {'skel': bridge('get_blueprint_skeleton', blueprint_path=BP)}
R['graph'] = bridge('get_blueprint_graph', blueprint_path=BP, graph_name='EventGraph', search='Make Weapon VFX',
                    detail='full', include_unconnected_pins=False)
json.dump(R, open(OUT, 'w'), indent=1, default=str)
