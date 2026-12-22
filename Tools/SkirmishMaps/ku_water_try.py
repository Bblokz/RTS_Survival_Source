"""Water look trials in memory (GPU editor)."""
import unreal
import ku_map_build as G
mel = unreal.MaterialEditingLibrary


def look(switch=None, colors=None, **scalars):
    mi = unreal.load_asset(G.WATER_MI)
    if switch is not None:
        print("UseRadixite was", mel.get_material_instance_static_switch_parameter_value(mi, "UseRadixite"), "set", mel.set_material_instance_static_switch_parameter_value(mi, "UseRadixite", switch))
    for k, v in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, k.replace("__", " "), v)
    for k, v in (colors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    mel.update_material_instance(mi)
    for a in G.W.all_actors():
        if a.get_actor_label().startswith("KU_Water"):
            a.set_is_temporarily_hidden_in_editor(False)
            c = a.static_mesh_component
            m = c.get_material(0)
            b = m.get_base_material()
            print(b.get_path_name(), b.get_editor_property("blend_mode"), "override", mi.get_editor_property("base_property_overrides"))
