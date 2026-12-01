import json, unreal
C='/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/'
b=unreal.UECPScriptBridge
for n in ['BP_Dest_PostApo_ConcreteFence','BP_Dest_PostApo_ConcreteFenceLong','BP_Dest_PostApo_ConcreteFenceCorner','BP_Dest_PostApo_ConcreteFenceGate']:
    r=json.loads(b.dispatch('blueprint','compile_blueprint',json.dumps({'blueprint_path':C+n})))
    unreal.log('CHECK %s compile %s' % (n, json.dumps({k:v for k,v in r.items() if k not in ('blueprint_path',)})[:1500]))
    g=json.loads(b.dispatch('blueprint','get_blueprint_graph',json.dumps({'blueprint_path':C+n,'graph_name':'EventGraph','detail':'full'})))
    nodes={x['id']:x for x in g['nodes']}
    ev=next(x for x in nodes.values() if x['handle']=='ev.BP_OnUnitDies')
    chain=[]; cur=ev
    while cur and cur.get('exec_to') and len(chain)<8:
        nxt=cur['exec_to'][0]['to']; cur=nodes.get(nxt); chain.append(cur['handle'] if cur else nxt)
    unreal.log('CHECK %s death chain %s' % (n, chain))
