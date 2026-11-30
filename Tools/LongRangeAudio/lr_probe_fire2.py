"""Read-only: burst settings + launch pins per weapon node, Soviet T-34 turret parent/pins."""
import json
import unreal
OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/probe_fire2.json'
R = {}
WANT = ('WeaponName', 'WeaponBurstMode', 'BurstCooldown', 'SingleBurstAmountMaxBurstAmount', 'MinBurstAmount',
        'LaunchSound', 'LaunchAttenuation')
BPS = {'Kar98': '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/Kar98/Ger_Weapon_Kar98',
       'MP40': '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/MP40/Ger_Weapon_MP40',
       'TigerE': '/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/TigerI/Ger_Turret_Tiger_E',
       'PzIIF': '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PZII_Turret/Ger_Turret_PZ_II_F',
       'T34_76': '/Game/RTS_Survival/Blueprints/Turrets/Russian/Medium/T34Turrets/T34_76/Rus_Turret_T34_76',
       'T34_76_Soviet': '/Game/RTS_Survival/Blueprints/Turrets/Russian/Medium/T34Turrets/T34_76/Rus_Turret_T34_76_Soviet'}
for k, bp in BPS.items():
    cls = unreal.load_class(None, bp + '.' + bp.rsplit('/', 1)[1] + '_C')
    try:
        R['parent_' + k] = cls.get_super_class().get_name() if cls else 'no class'
    except Exception as e:  # noqa: BLE001
        R['parent_' + k] = str(e)
    rows = []
    for gname in ('EventGraph', 'UserConstructionScript'):
        g = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', 'get_blueprint_graph', json.dumps(dict(
            blueprint_path=bp, graph_name=gname, detail='full', include_unconnected_pins=True, max_nodes=400))), strict=False)
        for n in g.get('nodes', []):
            pins = {p['name']: (str(p.get('default', '')).split('.')[-1] + (' <wired>' if p.get('connected_to') else ''))
                    for p in n.get('pins', []) if p['name'] in WANT}
            if pins:
                rows.append(dict(graph=gname, title=n.get('title'), pins=pins))
    R[k] = rows
json.dump(R, open(OUT, 'w'), indent=1, default=str)
print('LR_PROBE_FIRE2 done')
