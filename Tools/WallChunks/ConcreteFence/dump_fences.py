"""Read-only dump of the PostApo / Military concrete fence Blueprints: components, scale, mesh, hole + breach settings,
and the event graph (via the UECP script bridge when present). Run in a -nullrhi pythonscript commandlet."""
import json
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/WallChunks/ConcreteFence/dump.txt'
CONCRETE = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/'
BPS = ['BP_Dest_PostApo_ConcreteFence', 'BP_Dest_PostApo_ConcreteFenceLong', 'BP_Dest_PostApo_ConcreteFenceCorner',
       'BP_Dest_PostApo_ConcreteFenceGate', 'BP_Dest_Military_ConcreteFence_1', 'BP_Dest_Military_ConcreteFence_2']
lines = []


def log(s):
    lines.append(str(s))


def props(obj, names):
    out = {}
    for n in names:
        try:
            v = obj.get_editor_property(n)
            out[n] = v.get_path_name() if hasattr(v, 'get_path_name') else str(v)
        except Exception as e:
            out[n] = '<%s>' % e
    return out


for name in BPS:
    path = CONCRETE + name
    bp = unreal.load_asset(path)
    if not bp:
        log('MISSING ' + path)
        continue
    gen = unreal.BlueprintEditorLibrary.generated_class(bp)
    cdo = unreal.get_default_object(gen)
    log('=' * 100)
    try:
        parent = unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp).get_name()
    except Exception as e:
        parent = str(e)
    log('%s parent=%s' % (name, parent))
    log('  cdo health=%s' % props(cdo, ['health', 'damage_reduction']))
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = subsystem.k2_gather_subobject_data_for_blueprint(bp)
    for h in handles:
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if obj is None:
            continue
        cls = obj.get_class().get_name()
        info = '  comp %s (%s)' % (obj.get_name(), cls)
        if isinstance(obj, unreal.SceneComponent):
            info += ' rel_loc=%s rel_rot=%s scale=%s' % (obj.get_editor_property('relative_location'),
                                                         obj.get_editor_property('relative_rotation'),
                                                         obj.get_editor_property('relative_scale3d'))
        if isinstance(obj, unreal.StaticMeshComponent):
            sm = obj.get_editor_property('static_mesh')
            info += ' mesh=%s mats=%s' % (sm.get_path_name() if sm else None,
                                          [m.get_path_name() if m else None for m in obj.get_editor_property('override_materials')])
            if sm:
                b = sm.get_bounding_box()
                info += ' bounds=%s..%s' % (b.min, b.max)
        log(info)
        if cls in ('WallHoleDamageComponent', 'WallTankBreachComponent'):
            for p in sorted(dir(obj)):
                if p.startswith('_'):
                    continue
                try:
                    v = obj.get_editor_property(p)
                except Exception:
                    continue
                log('     %s = %s' % (p, str(v)[:1500]))
    bridge = getattr(unreal, 'UECPScriptBridge', None)
    if bridge:
        for graph in ('EventGraph', 'UserConstructionScript'):
            try:
                res = bridge.dispatch('blueprint', 'get_blueprint_graph', json.dumps(
                    {'blueprint_path': path, 'graph_name': graph, 'detail': 'full'}))
                log('  GRAPH %s: %s' % (graph, res))
            except Exception as e:
                log('  GRAPH %s failed: %s' % (graph, e))
    else:
        log('  (no UECPScriptBridge)')

import os
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, 'w', encoding='utf-8').write('\n'.join(lines))
unreal.log('FENCE_DUMP done %d lines' % len(lines))
