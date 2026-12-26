"""Read-only: parameters of the ammunition explosion's materials. Writes probe_pyro.json."""
import json
import unreal
M = unreal.MaterialEditingLibrary
P = '/Game/MsvFx_Niagara_Explosion_Pack_01/Resources/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/vault/'
R = {}
for n in ('MI_Pyro_Explosion_02', 'MI_Pyro_Explosion_04', 'MI_Soil_Exp_01'):
    m = unreal.load_asset(P + 'Materials/InstanceMTL/' + n)
    R[n] = dict(parent=m.get_editor_property('parent').get_path_name(),
                scalars={str(p): M.get_material_instance_scalar_parameter_value(m, p) for p in M.get_scalar_parameter_names(m)},
                vectors={str(p): str(M.get_material_instance_vector_parameter_value(m, p)) for p in M.get_vector_parameter_names(m)},
                textures={str(p): (M.get_material_instance_texture_parameter_value(m, p) or m).get_path_name() for p in M.get_texture_parameter_names(m)})
json.dump(R, open(OUT + 'probe_pyro.json', 'w'), indent=1)
unreal.log_warning('VAULT_PYRO DONE')
