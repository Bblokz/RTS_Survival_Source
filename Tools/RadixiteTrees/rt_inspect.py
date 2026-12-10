"""Read-only: parameters of the Wpo tree masters and M_PhytoTree, and the dead-spruce BP the trees copy."""
import json
import unreal
OUT = 'D:/UE5Projects/RTS_Survival/Saved/RadixiteTrees/inspect.json'
mel = unreal.MaterialEditingLibrary
res = {}
for p in ['/Game/RTS_Survival/Blueprints/Environment/WpoTreeFoliage/MasterMats/M_Trunks_01',
          '/Game/RTS_Survival/Blueprints/Environment/WpoTreeFoliage/MasterMats/M_Foilage_00',
          '/Game/RTS_Survival/Blueprints/Environment/Prypyat/Phytophage/Trees/M_PhytoTree',
          '/Game/RTS_Survival/Blueprints/Environment/OreMountains/MineralFlora/Trees/Materials/MI_OreFloraTrees_Cards']:
    m = unreal.load_asset(p)
    if m is None:
        res[p] = 'missing'; continue
    base = m if isinstance(m, unreal.Material) else m.get_base_material()
    d = dict(base=base.get_path_name(),
             scalars=[str(x) for x in mel.get_scalar_parameter_names(base)],
             vectors=[str(x) for x in mel.get_vector_parameter_names(base)],
             textures=[str(x) for x in mel.get_texture_parameter_names(base)],
             statics=[str(x) for x in mel.get_static_switch_parameter_names(base)],
             blend=str(base.get_editor_property('blend_mode')), shading=str(base.get_editor_property('shading_model')),
             two_sided=base.get_editor_property('two_sided'))
    try:
        d['emissive_node'] = str(mel.get_material_property_input_node(base, unreal.MaterialProperty.MP_EMISSIVE_COLOR))
    except Exception as e:
        d['emissive_node'] = 'ERR ' + str(e)
    try:
        d['num_expr'] = mel.get_num_material_expressions(base)
    except Exception:
        pass
    res[p] = d
json.dump(res, open(OUT, 'w'), indent=1)
unreal.log('RT_INSPECT done')
