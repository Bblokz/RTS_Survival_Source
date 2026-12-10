"""Read-only: how the dead trees are set up for shell holes (WallHoleDamage) and what the copied spruce BP holds."""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/RadixiteTrees/inspect_holes.json'
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDL = unreal.SubobjectDataBlueprintFunctionLibrary


def comps(bp):
    out, seen = {}, set()
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = SDL.get_object_for_blueprint(SDL.get_data(h), bp)
        if o is None or not isinstance(o, unreal.ActorComponent) or o.get_path_name() in seen:
            continue
        seen.add(o.get_path_name())
        out[o.get_name().replace('_GEN_VARIABLE', '')] = o
    return out


def struct(s):
    d = {}
    for name in dir(s):
        if name.startswith('_'):
            continue
        try:
            v = s.get_editor_property(name)
        except Exception:  # noqa: BLE001
            continue
        d[name] = str(v)[:200]
    return d


res = {}
for p in ['/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/BP_Scorch_Dest_DeadTree_Radixite',
          '/Game/RTS_Survival/Blueprints/Environment/OreMountains/DeadForest/BP_OreDeadSpruce_Survivor_9m',
          '/Game/RTS_Survival/Blueprints/Environment/RadixiteTrees/BP_RadTree_Giftlaub_Flaschenbaum']:
    bp = unreal.load_asset(p)
    d = dict(parent=str(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp)) if hasattr(unreal.BlueprintEditorLibrary, 'get_blueprint_parent_class') else '', components={})
    cdo = unreal.get_default_object(bp.generated_class())
    for n in ('Health', 'DamageReduction', 'TankDestructionType'):
        try:
            d[n] = str(cdo.get_editor_property(n))
        except Exception:  # noqa: BLE001
            pass
    for n, c in comps(bp).items():
        e = dict(cls=c.get_class().get_name())
        if isinstance(c, unreal.StaticMeshComponent):
            sm = c.get_editor_property('static_mesh')
            e['mesh'] = sm.get_path_name() if sm else None
            e['materials'] = [m.get_path_name() if m else None for m in c.get_editor_property('override_materials')]
        if c.get_class().get_name() == 'WallHoleDamageComponent':
            for k in ('WallMeshComponentName', 'MaskStorage', 'bLetShellsPassThrough'):
                e[k] = str(c.get_editor_property(k))
            e['DamagedMaterials'] = [m.get_path_name() if m else None for m in c.get_editor_property('DamagedMaterials')]
            e['DebrisMeshes'] = [m.get_path_name() if m else None for m in c.get_editor_property('DebrisMeshes')]
            for k in ('HoleSettings', 'GridSettings', 'CollapseSettings'):
                e[k] = struct(c.get_editor_property(k))
        d['components'][n] = e
    res[p] = d
json.dump(res, open(OUT, 'w'), indent=1)
unreal.log('RT_INSPECT holes done')
