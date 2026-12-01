"""PostApo concrete fences die in place (2026-12-01): BP_OnUnitDies no longer runs CollapseIntoPieces(false) +
VerticalDestruction (a 50-80 cm sink with a metal collapse sound). The event now goes straight to the old Scavenging
branch (small explosion when a scavenger takes it); the crumble itself is C++ (UWallTankBreachComponent,
bCrumbleInPlaceOnDeath, set by Breach/fence_breach_setup.py). delete_nodes is refused headless, so the two old nodes are
left unconnected (orphaned) instead.

Run headless: UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this> -nullrhi (BpGeneratorUltimate enabled).
REWIRE_DOCS=1 in the environment only prints the UECP action docs.
"""
import json
import os
import unreal

CONCRETE = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/'
BPS = ['BP_Dest_PostApo_ConcreteFence', 'BP_Dest_PostApo_ConcreteFenceLong', 'BP_Dest_PostApo_ConcreteFenceCorner',
       'BP_Dest_PostApo_ConcreteFenceGate']
bridge = unreal.UECPScriptBridge


def call(action, **args):
    res = bridge.dispatch('blueprint', action, json.dumps(args))
    try:
        return json.loads(res)
    except Exception:
        return {'raw': res}


if os.environ.get('REWIRE_DOCS') == '1':
    for action in ('connect_pins', 'disconnect_pins', 'break_pin_links', 'get_blueprint_graph', 'compile_blueprint'):
        try:
            unreal.log('REWIRE_DOCS %s: %s' % (action, bridge.action_docs('blueprint', action)[:3000]))
        except Exception as e:
            unreal.log('REWIRE_DOCS %s failed: %s' % (action, e))
    unreal.log('REWIRE_DOCS search: %s' % bridge.search_actions('pin')[:3000])
    raise SystemExit


def death_chain(path):
    graph = call('get_blueprint_graph', blueprint_path=path, graph_name='EventGraph', detail='full')
    nodes = {n['id']: n for n in graph.get('nodes', [])}
    event = next(n for n in nodes.values() if n['handle'] == 'ev.BP_OnUnitDies')
    branch = next((n for n in nodes.values() if n['handle'] == 'k2.Branch'), None)
    first = [e['to'] for e in event.get('exec_to', [])]
    return nodes, event, branch, first


for name in BPS:
    path = CONCRETE + name
    nodes, event, branch, first = death_chain(path)
    first_handles = [nodes[i]['handle'] for i in first if i in nodes]
    unreal.log('REWIRE %s death starts with %s' % (name, first_handles))
    if branch is None:
        unreal.log('REWIRE %s: no Scavenging branch, left as is' % name)
        continue
    if first == [branch['id']]:
        unreal.log('REWIRE %s already rewired' % name)
        continue
    # keep_existing_chain false: the event's old chain (CollapseIntoPieces -> VerticalDestruction) is replaced.
    res = call('connect_pins', blueprint_path=path, graph_name='EventGraph', from_node=event['id'], from_pin='then',
               to_node=branch['id'], to_pin='execute', keep_existing_chain=False)
    unreal.log('REWIRE %s connect: %s' % (name, json.dumps(res)[:600]))
    nodes, event, branch, first = death_chain(path)
    if first != [branch['id']]:
        unreal.log('REWIRE FAIL %s death still starts with %s' % (name, [nodes[i]['handle'] for i in first if i in nodes]))
        continue
    res = call('compile_blueprint', blueprint_path=path)
    unreal.log('REWIRE %s compile: %s' % (name, json.dumps(res)[:400]))
    ok = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    unreal.log('REWIRE %s SAVED=%s' % (name, ok))
