"""Finds how the bridge places Make-struct nodes, on an unsaved copy of the ML-20 gun."""
import json
import sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
from nw_common import *  # noqa: F403
B = unreal.UECPScriptBridge
out = {'docs': str(B.action_docs('blueprint', 'build_blueprint_graph'))[:6000], 'umbrella': str(B.search_actions('make struct node'))[:2500]}
P = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/BP_TW_ML20'
T = '/Game/_NwTemp/BP_NwProbe'
EAL.duplicate_asset(P, T)
for label, args in (('handle', dict(handle='k2.Make InitWeaponStateRailRocket')), ('handle2', dict(handle='k2.MakeStruct', inputs={'struct': 'InitWeaponStateRailRocket'})),
                    ('type', dict(type='make_struct', inputs={'struct': 'InitWeaponStateRailRocket'})),
                    ('type2', dict(type='make_struct:InitWeaponStateRailRocket')), ('type3', dict(handle='make.InitWeaponStateRailRocket')),
                    ('self', dict(handle='fn.Self.SetupRailRocketWeapon')), ('call', dict(handle='fn.CPPTurretsMaster.SetupRailRocketWeapon'))):
    out[label] = uecp('blueprint', 'place_node', must=False, blueprint_path=T, graph_name='EventGraph', x=2000, y=0, **args)
open(PROJECT + 'Saved/Nebelwerfer/dump/make_probe.json', 'w', encoding='utf-8').write(json.dumps(out, indent=1))
log('probe written')
