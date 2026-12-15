"""M_GerRadar and MM_Ger_Infantry_Weapons got the skeletal-mesh usage for the MG tower's gun. Any NomadicDeploy
(VAT, 6 UV) material instance directly under them must parent to the static-only <master>_NomadicDeploy copy, or the
cook drops its shader map (see Source/Tools/NomadicDeploy/README.md). Finds and reparents them. MGTOWER_FIX lines."""
import os
import unreal

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()
APPLY = os.environ.get('MGTOWER_STEPS', '') == 'apply'
MASTERS = ['/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/HQ/HQRadar/Mat/M_GerRadar',
           '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/MMaterial/MM_Ger_Infantry_Weapons']
options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=False, include_hard_package_references=True)
for master_path in MASTERS:
    master = unreal.load_asset(master_path)
    for package in registry.get_referencers(master_path, options) or []:
        package = str(package)
        asset = unreal.load_asset(package)
        if not isinstance(asset, unreal.MaterialInstanceConstant) or asset.get_editor_property('parent') != master:
            continue
        deploy = mel.get_material_instance_static_switch_parameter_value(asset, 'NomadicDeploy')
        unreal.log('MGTOWER_FIX child %s deploy_switch %s' % (package, deploy))
        if not deploy:
            continue
        copy_path = master_path + '_NomadicDeploy'
        if not eal.does_asset_exist(copy_path):
            unreal.log('MGTOWER_FIX no static-only copy for %s' % master_path)
            continue
        if APPLY:
            mel.set_material_instance_parent(asset, unreal.load_asset(copy_path))
            mel.update_material_instance(asset)
            unreal.log('MGTOWER_FIX reparented %s -> %s saved %s' % (package, copy_path, eal.save_loaded_asset(asset, False)))
unreal.log('MGTOWER_FIX done apply=%s' % APPLY)
