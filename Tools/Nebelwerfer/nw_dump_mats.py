"""Prints every material slot of the launcher, rocket and wreck."""
import sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
from nw_common import *  # noqa: F403
mesh = components(unreal.load_asset(GUN))['WeaponMesh']
sk = mesh.get_editor_property('skeletal_mesh_asset')
log('sk', sk.get_path_name(), [(str(m.get_editor_property('material_slot_name')), m.get_editor_property('material_interface')) for m in sk.get_editor_property('materials')])
log('override', mesh.get_editor_property('override_materials'))
for path in (ROCKET, WRECK_MESH):
    m = unreal.load_asset(path)
    log(path, [(str(s.material_slot_name), s.material_interface) for s in m.static_materials])
for mi in ('MI_Nebelwerfer', 'MI_Nebelwerfer_Burnt', 'MI_Nebelwerfer_Rocket'):
    a = unreal.load_asset(MATERIALS + '/' + mi)
    names = unreal.MaterialEditingLibrary.get_texture_parameter_names(a)
    log(mi, a.get_editor_property('parent').get_path_name(), {str(n): unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(a, n).get_name() for n in names})
finish('MATS')
