"""The DShK pit gun (SK_DShKPit_Gun, used by the DShK pit and the wall platforms) drew WorldGridMaterial: its import
assigned M_IS2, which is not marked for skeletal meshes. M_IS2 is a shared master, and skeletal usage on shared
masters breaks VAT deploy instances, so the gun gets its own copy M_DShKPit_Gun with skeletal usage on.
   run_wp.sh wp_fix_dshk.py"""
import unreal
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
GUN = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Meshes/SK_DShKPit_Gun'
IS2 = '/Game/RTS_Survival/Blueprints/Turrets/Russian/HullWeapons/Meshes/M_IS2'
COPY = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Meshes/M_DShKPit_Gun'
def log(*a): unreal.log('WPFIX ' + ' '.join(str(x) for x in a))
if not EAL.does_asset_exist(COPY):
    EAL.duplicate_asset(IS2, COPY)
mat = unreal.load_asset(COPY)
mat.set_editor_property('used_with_skeletal_mesh', True)
MEL.recompile_material(mat)
log('copy saved', EAL.save_loaded_asset(mat, False), 'skeletal', mat.get_editor_property('used_with_skeletal_mesh'))
mesh = unreal.load_asset(GUN)
old = mesh.get_editor_property('materials')
slots = list(old)
for slot in slots:
    slot.set_editor_property('material_interface', mat)

mesh.modify()
mesh.set_editor_property('materials', slots)
log('after set', [s.get_editor_property('material_interface').get_path_name() for s in mesh.get_editor_property('materials')])
log('mesh saved', EAL.save_loaded_asset(mesh, False))
mesh = unreal.load_asset(GUN)
log('slots', [s.get_editor_property('material_interface').get_path_name() for s in mesh.get_editor_property('materials')])
