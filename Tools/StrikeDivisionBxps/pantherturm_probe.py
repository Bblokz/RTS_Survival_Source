"""Read-only probe for the Pantherturm BXP: dump the turret-carrying BXPs we may copy and the Panther D turret actor.
Run: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi -unattended
Writes Saved/Pantherturm/probe.txt. Saves nothing."""
import json
import os

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/Pantherturm/probe.txt'
os.makedirs(os.path.dirname(OUT), exist_ok=True)
f = open(OUT, 'w', encoding='utf-8')


def w(s):
    f.write(s + '\n')


SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary
BPS = [
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/PZ38TTurretBunker/Ger_BXP_PZ38TTurretBunker',
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/SchreckFrame/Ger_Bxp_LFactorySchreckFrame',
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/MedFactory/SchuerzenRack/Ger_Bxp_MedFactorySchuerzenRack',
    '/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/PantherTurrets/PantherD/Ger_Turret_PantherD',
]


def chain(cls):
    out = []
    c = cls
    while c is not None:
        out.append(c.get_name())
        try:
            c = unreal.SystemLibrary.get_super_class(c) if hasattr(unreal.SystemLibrary, 'get_super_class') else None
        except Exception:
            c = None
        if len(out) > 12:
            break
    return out


def uecp(action, category='blueprint', **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {'raw': raw[:2000]}


for path in BPS:
    bp = unreal.load_asset(path)
    w('=' * 100)
    w('BP %s  class=%s' % (path, bp.get_class().get_name() if bp else None))
    if bp is None:
        continue
    gen = bp.generated_class()
    w('  parent chain: %s' % chain(gen))
    try:
        w('  parent class: %s' % bp.get_editor_property('parent_class'))
    except Exception as e:
        w('  parent class err %s' % e)
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        data = SDS.k2_find_subobject_data_from_handle(handle)
        obj = SLIB.get_object_for_blueprint(data, bp)
        if obj is None:
            continue
        extra = ''
        if isinstance(obj, unreal.ChildActorComponent):
            extra = 'child=%s' % obj.get_editor_property('child_actor_class')
        if isinstance(obj, unreal.SceneComponent):
            try:
                extra += ' parent=%s socket=%s loc=%s rot=%s' % (obj.get_attach_parent().get_name() if obj.get_attach_parent() else None,
                                                             obj.get_attach_socket_name(), obj.get_editor_property('relative_location'),
                                                             obj.get_editor_property('relative_rotation'))
            except Exception as e:
                extra += ' (attach err %s)' % e
        if isinstance(obj, unreal.StaticMeshComponent):
            sm = obj.get_editor_property('static_mesh')
            extra += ' mesh=%s tags=%s' % (sm.get_path_name() if sm else None, list(obj.get_editor_property('component_tags')))
        if isinstance(obj, unreal.SkeletalMeshComponent):
            sk = obj.get_editor_property('skeletal_mesh_asset') if hasattr(obj, 'skeletal_mesh_asset') else None
            extra += ' skel=%s' % (sk.get_path_name() if sk else None)
        w('  comp %-40s %-36s %s' % (obj.get_name(), obj.get_class().get_name(), extra))
        if obj.get_class().get_name() in ('HealthComponent', 'WallHoleDamageComponent'):
            for prop in ('HealthLevelsToNotifyOn', 'DamagedMaterials', 'WallMeshComponentName'):
                try:
                    w('      %s = %s' % (prop, obj.get_editor_property(prop)))
                except Exception:
                    pass
    cdo = unreal.get_default_object(gen)
    for prop in ('AimOffsetPoints', 'M_TurretSocketName', 'TurretSocketName'):
        try:
            w('  cdo %s = %s' % (prop, cdo.get_editor_property(prop)))
        except Exception:
            pass
    for graph in ('EventGraph', 'UserConstructionScript', 'Bp_OnHealthChanged'):
        g = uecp('get_blueprint_graph', blueprint_path=path, graph_name=graph, detail='full', include_unconnected_pins=False)
        nodes = g.get('nodes', [])
        w('  graph %s: %d nodes' % (graph, len(nodes)))
        for n in nodes:
            pins = [(p.get('name'), p.get('default_value')) for p in n.get('pins', []) if p.get('default_value') not in (None, '', '0', 'false', '0.0')]
            w('    node %s %s | %s' % (n.get('title') or n.get('name'), n.get('id', '')[:8], pins[:8]))
f.close()
unreal.log('PANTHERTURM_PROBE done')
