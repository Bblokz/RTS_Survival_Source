"""MM_Ger_Infantry_Weapons now has the skeletal usage (MG tower gun). The Barracks deploy MI under it gets the
pipeline's static-only copy MM_Ger_Infantry_Weapons_NomadicDeploy (as ue_deploy_mis.static_only). MGTOWER_FIX lines."""
import unreal
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
MASTER = '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/MMaterial/MM_Ger_Infantry_Weapons'
COPY = MASTER + '_NomadicDeploy'
MI = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/NomadicDeploy/Barracks/MI_Barracks_Deploy_02'
if not eal.does_asset_exist(COPY):
    eal.duplicate_asset(MASTER, COPY)
copy = unreal.load_asset(COPY)
for usage in ('used_with_skeletal_mesh', 'used_with_morph_targets', 'used_with_clothing'):
    copy.set_editor_property(usage, False)
mel.recompile_material(copy)
unreal.log('MGTOWER_FIX copy saved %s' % eal.save_loaded_asset(copy, False))
mi = unreal.load_asset(MI)
mel.set_material_instance_parent(mi, copy)
mel.update_material_instance(mi)
unreal.log('MGTOWER_FIX %s parent %s switch %s saved %s' % (MI.split('/')[-1], mi.get_editor_property('parent').get_name(),
           mel.get_material_instance_static_switch_parameter_value(mi, 'NomadicDeploy'), eal.save_loaded_asset(mi, False)))
