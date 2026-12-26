"""Read-only: materials and parameters of plant meshes, and of the tenements' wall and rubble instances."""
import json
import unreal
MEL = unreal.MaterialEditingLibrary
E = '/Game/RTS_Survival/Blueprints/Environment/'
out = {}
for p in ('OreMountains/MineralFlora/Trees/Meshes/SM_OreFlora_OchreBirch_8m', 'OreMountains/MineralFlora/Bushes/Meshes/SM_OreFlora_BrambleClumpOchre',
          'Kursk/Vegetation/Meshes/SM_KUV_Fescue_Clump', 'Kursk/Vegetation/Meshes/SM_KUV_Blackthorn_A', 'Kursk/Vegetation/Meshes/SM_KUV_Tumbleweed_A', 'Kursk/Vegetation/Meshes/SM_KUV_Wormwood_A',
          'Kursk/Vegetation/Meshes/SM_KUV_TallGrass_A'):
    m = unreal.load_asset(E + p)
    b = m.get_bounding_box()
    r = dict(tris=[m.get_num_triangles(i) for i in range(m.get_num_lods())], size=[round(b.max.x - b.min.x), round(b.max.y - b.min.y), round(b.min.z), round(b.max.z)], mats={})
    for s in m.get_editor_property('static_materials'):
        mi = s.get_editor_property('material_interface')
        d = dict(path=mi.get_path_name())
        if isinstance(mi, unreal.MaterialInstanceConstant):
            d['vec'] = {str(n): [round(x, 3) for x in MEL.get_material_instance_vector_parameter_value(mi, n).to_tuple()] for n in MEL.get_vector_parameter_names(mi)}
            d['sca'] = {str(n): round(MEL.get_material_instance_scalar_parameter_value(mi, n), 3) for n in MEL.get_scalar_parameter_names(mi)}
            d['tex'] = {str(n): str(getattr(MEL.get_material_instance_texture_parameter_value(mi, n), 'get_path_name', lambda: None)()) for n in MEL.get_texture_parameter_names(mi)}
        r['mats'][str(s.get_editor_property('material_slot_name'))] = d
    out[p.rsplit('/', 1)[1]] = r
for n in ('MI_WAR_Wall_Cream', 'MI_WAR_Wall_Cream_Holes', 'MI_WAR_Rubble', 'MI_WAR_Rubble_Foot'):
    mi = unreal.load_asset(E + 'Warsaw/Tenements/Materials/' + n)
    out[n] = dict(vec={str(k): [round(x, 3) for x in MEL.get_material_instance_vector_parameter_value(mi, k).to_tuple()] for k in MEL.get_vector_parameter_names(mi)},
                  sca={str(k): round(MEL.get_material_instance_scalar_parameter_value(mi, k), 3) for k in MEL.get_scalar_parameter_names(mi)}, tex=[str(k) for k in MEL.get_texture_parameter_names(mi)])
json.dump(out, open('D:/UE5Projects/RTS_Survival/Saved/Warsaw/landmarks/plants_probe.json', 'w'), indent=1)
unreal.log('WLMB PROBE DONE')
