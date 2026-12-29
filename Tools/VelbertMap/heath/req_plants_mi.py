import unreal
m = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/Materials/MI_VEL_Plants")
L = unreal.MaterialEditingLibrary
(lambda *a: None)("HEATH PLANTS_MI", {str(n): str(L.get_material_instance_vector_parameter_value(m, n)) for n in L.get_vector_parameter_names(m)}, {str(n): round(L.get_material_instance_scalar_parameter_value(m, n), 3) for n in L.get_scalar_parameter_names(m)})
unreal.log_warning("HEATH PLANTS_MI A %s B %s" % (L.get_material_instance_vector_parameter_value(m, "TintA"), L.get_material_instance_vector_parameter_value(m, "TintB")))
