"""Living pale spruces: copies of BP_WpoSpruce_* with drier needles. What a source really shows is read from a spawned actor (the template can hold a placeholder; BP_WpoSpruce_SmallDark shows one even when placed). Report: survivors_ue.json"""
import json
import sys

import unreal

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks']
import heath_ue as h  # noqa: E402

W = '/Game/RTS_Survival/Blueprints/Environment/WpoTreeFoliage/Spruces/'
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
SDS, SDL = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary


def shown(path):
    a = eas.spawn_actor_from_class(h.EAL.load_blueprint_class(path), unreal.Vector(0, 0, 0))
    out = []
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        if c.static_mesh:
            b = c.static_mesh.get_bounding_box()
            out.append(dict(comp=c.get_name(), mesh=c.static_mesh, mats=[c.get_material(i) for i in range(c.get_num_materials())], scale=[round(q, 2) for q in c.get_world_scale().to_tuple()], high=round((b.max.z - b.min.z) * c.get_world_scale().z)))
    eas.destroy_actor(a)
    return out


names = lambda s: [dict(comp=q['comp'], mesh=q['mesh'].get_name(), mats=[m and m.get_name() for m in q['mats']], scale=q['scale'], high=q['high']) for q in s]      # noqa: E731
rep = {n: names(shown(W + n)) for n in ('BP_WpoSpruce_1', 'BP_WpoSpruce_Small', 'BP_WpoSpruce_SmallDark', 'BP_WpoSpruce_Tall', 'BP_WpoSpruce_TallDark')}
for name, src, dry, bright in (('Survivor_a', 'BP_WpoSpruce_Small', 0.45, 1.2), ('Survivor_b', 'BP_WpoSpruce_1', 0.35, 1.1), ('Survivor_c', 'BP_WpoSpruce_Tall', 0.55, 1.3)):
    p = h.HOME + '/BP_VEL_Tree_' + name
    if h.EAL.does_asset_exist(p):
        h.EAL.delete_asset(p)                              # my own copy of the first try
    bp = h.EAL.duplicate_asset(W + src, p)
    tree = next(q for q in shown(W + src) if q['comp'].startswith('Tree'))
    mats = []
    for i, old in enumerate(tree['mats']):
        new = old
        if isinstance(old, unreal.MaterialInstanceConstant) and 'Desaturation' in [str(k) for k in h.mel.get_scalar_parameter_names(old)]:
            q = h.HOME + '/Materials/MI_VEL_%s' % name
            new = unreal.load_asset(q) if h.EAL.does_asset_exist(q) else h.EAL.duplicate_asset(old.get_path_name(), q)
            h.mel.set_material_instance_scalar_parameter_value(new, 'Desaturation', dry)
            h.mel.set_material_instance_scalar_parameter_value(new, 'Brightness', bright * h.mel.get_material_instance_scalar_parameter_value(old, 'Brightness'))
            h.mel.update_material_instance(new)
            h.save(new)
        mats.append(new)
    for k in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = SDL.get_object_for_blueprint(SDL.get_data(k), bp)
        if isinstance(o, unreal.StaticMeshComponent) and o.get_name().startswith('Tree'):
            o.set_editor_property('override_materials', mats)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    h.save(bp)
    rep[name] = names(shown(p))
    if not any('MI_VEL_' in str(m) for q in rep[name] for m in q['mats']):
        h.fail('own needles do not show on', name, rep[name])
for old in ('MI_VEL_Survivor_a_0', 'MI_VEL_Survivor_b_0', 'MI_VEL_Survivor_a_1', 'MI_VEL_Survivor_b_1'):      # of the first try
    if h.EAL.does_asset_exist(h.HOME + '/Materials/' + old):
        h.EAL.delete_asset(h.HOME + '/Materials/' + old)
h.write_report('survivors_ue.json', rep)
for k, v in rep.items():
    h.log(k, v)
