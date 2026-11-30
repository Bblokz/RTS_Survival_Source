"""Read-only: near Random flags in the demo cues, real weapon fire data, and skirmish units' turret dependencies."""
import json
import unreal
OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/probe_fire.json'
R = {}
LR = '/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/'
def rand_info(node):
    out = []
    def walk(n, d=0):
        if n is None: return
        if isinstance(n, unreal.SoundNodeRandom):
            out.append(dict(depth=d, weights=list(n.get_editor_property('weights')),
                            wo_repl=n.get_editor_property('randomize_without_replacement'),
                            kids=[(c.get_editor_property('sound_wave').get_name() if isinstance(c, unreal.SoundNodeWavePlayer) and c.get_editor_property('sound_wave') else c.get_class().get_name()) for c in n.get_editor_property('child_nodes')]))
        for c in n.get_editor_property('child_nodes') or []: walk(c, d + 1)
    walk(node)
    return out
for c in ['S_LR_Kar98', 'S_LR_MP40', 'S_LR_PzII_20mm', 'S_LR_TankMG']:
    R[c] = rand_info(unreal.load_asset(LR + c).get_editor_property('first_node'))
for p in ['/Game/RTS_Survival/Sounds/WeaponSounds/SmallArms/Rifles/German/MP40/S_FireWeapon_MP40_Single',
          '/Game/RTS_Survival/Sounds/WeaponSounds/SmallArms/Rifles/German/Kar/S_FireWeapon_Kar',
          '/Game/RTS_Survival/Sounds/WeaponSounds/SmallCaliber/20MMAuto/S_FireWeapon_20MM_Auto']:
    R[p.split('/')[-1]] = rand_info(unreal.load_asset(p).get_editor_property('first_node'))
KEYS = ('FireMode', 'MaxBurstAmount', 'MinBurstAmount', 'BurstCooldown', 'BaseCooldown', 'ReloadSpeed', 'MagCapacity',
        'bPlayLaunchSoundOncePerBurst', 'TimeBetweenShots', 'Cooldown', 'WeaponName')
BPS = {'Kar98': '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/Kar98/Ger_Weapon_Kar98',
       'MP40': '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/MP40/Ger_Weapon_MP40',
       'TigerE': '/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/TigerI/Ger_Turret_Tiger_E',
       'PzIIF': '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PZII_Turret/Ger_Turret_PZ_II_F',
       'T34_76': '/Game/RTS_Survival/Blueprints/Turrets/Russian/Medium/T34Turrets/T34_76/Rus_Turret_T34_76'}
for k, bp in BPS.items():
    for search in ('Make WeaponData', 'WeaponData'):
        g = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', 'get_blueprint_graph', json.dumps(dict(
            blueprint_path=bp, graph_name='EventGraph', search=search, detail='full', include_unconnected_pins=True))), strict=False)
        nodes = [n for n in g.get('nodes', []) if 'Make' in n.get('title', '') and 'Weapon' in n.get('title', '')]
        if nodes:
            break
    R['wd_' + k] = [dict(title=n['title'], pins={p['name']: p.get('default') for p in n['pins']
                                                 if any(key.lower() in p['name'].lower() for key in KEYS) or 'Fire' in p['name'] or 'Burst' in p['name'] or 'Cool' in p['name'] or 'Reload' in p['name'] or 'Mag' in p['name']})
                    for n in nodes]
ar = unreal.AssetRegistryHelpers.get_asset_registry()
opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
for u in ['/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476_Soviet',
          '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Ger_Vehicle_TigerE',
          '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F',
          '/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/Ger_Inf_Kar',
          '/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/LMGSquad/Ger_Inf_Mp40']:
    deps = [str(d) for d in (ar.get_dependencies(u, opt) or [])]
    R['deps_' + u.split('/')[-1]] = [d.split('/')[-1] for d in deps if any(k in d for k in ('Turret', 'Weapon', 'Rus_Vehicle_T3476'))]
json.dump(R, open(OUT, 'w'), indent=1, default=str)
print('LR_PROBE_FIRE done')
