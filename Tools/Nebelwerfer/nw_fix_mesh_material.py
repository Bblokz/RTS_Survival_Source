"""Puts MI_Nebelwerfer on the launcher mesh without a reimport, then reports skeletal usage of the parent material."""
import sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
from nw_common import *  # noqa: F403
path = ROOT + '/Mesh/SK_TW_Nebelwerfer'
mesh = unreal.load_asset(path)
mesh.modify()
slots = []
for old in mesh.get_editor_property('materials'):
    slot = unreal.SkeletalMaterial()
    slot.import_text(old.export_text())
    slot.set_editor_property('material_interface', unreal.load_asset(MATERIALS + '/MI_Nebelwerfer'))
    slots.append(slot)
mesh.set_editor_property('materials', slots)
now = [(str(s.get_editor_property('material_slot_name')), s.get_editor_property('material_interface').get_name()) for s in mesh.get_editor_property('materials')]
log('slots', now, [s.export_text() for s in mesh.get_editor_property('materials')])
if any(n != 'MI_Nebelwerfer' for _, n in now):
    fail('material not assigned')
else:
    save(path)
parent = unreal.load_asset(MATERIALS + '/MI_Nebelwerfer').get_editor_property('parent')
log('parent usage skeletal', parent.get_editor_property('used_with_skeletal_mesh'), 'instanced', parent.get_editor_property('used_with_instanced_static_meshes'),
    'dirty', parent.get_outermost().get_name() in [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()])
sfh = components(unreal.load_asset('/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/BP_TW_Sfh18'))['WeaponMesh'] if EAL.does_asset_exist('/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/BP_TW_Sfh18') else None
if sfh:
    log('sfh18', [(m.get_editor_property('material_interface').get_path_name(), m.get_editor_property('material_interface').get_base_material().get_name()) for m in sfh.get_editor_property('skeletal_mesh_asset').get_editor_property('materials')])
finish('MESHMAT')
