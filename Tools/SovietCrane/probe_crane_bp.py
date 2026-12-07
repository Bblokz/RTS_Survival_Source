import json, unreal
OUT = open('D:/UE5Projects/RTS_Survival/Saved/SovietCrane/probe_crane_bp.txt', 'w', encoding='utf-8')
def dump(path):
    snap = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', 'get_blueprint_graph', json.dumps(dict(
        blueprint_path=path, graph_name='EventGraph', detail='full', include_unconnected_pins=True))), strict=False)
    for n in snap.get('nodes', []):
        title = n.get('title') or n.get('name')
        pins = [(p.get('name'), p.get('default_value') or p.get('default'), len(p.get('linked_to', []) or p.get('links', []) or [])) for p in n.get('pins', [])]
        OUT.write('NODE %s %s\n' % (title, pins))
B = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/'
for p in [B + 'RusBuildings/ConstructionCrane/Rus_Bxp_ConstructionCrane']:
    OUT.write('== %s\n' % p); dump(p)
OUT.close()
