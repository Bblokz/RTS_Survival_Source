"""Read-only: deploy MI parents and the skeletal usage flags of the tower's masters."""
import unreal
eal = unreal.EditorAssetLibrary
for b in ('BxpMGTower', 'BxpHQPlatform'):
    for i in range(3):
        p = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/BxpDeploy/%s/MI_%s_Deploy_%02d' % (b, b, i)
        mi = unreal.load_asset(p)
        unreal.log('MGTOWER_MAT %s parent %s' % (p.split('/')[-1], mi.get_editor_property('parent').get_path_name() if mi else None))
for name in ('M_GerRadar', 'M_PantherII_Sheets', 'M_GerSandBagScaffold_Atlas', 'MM_Ger_Infantry_Weapons'):
    for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_package_name  and []:
        pass
flak = unreal.load_asset('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/HQ/HQFlakDefense/BM/SM_Ger_Bxp_HQFlakPosition_BuildingMesh')
for s in flak.static_materials:
    m = s.material_interface
    root = m
    while isinstance(root, unreal.MaterialInstance):
        root = root.get_editor_property('parent')
    unreal.log('MGTOWER_MAT slot %s root %s skel %s copy_exists %s' % (m.get_path_name(), root.get_path_name(),
               root.get_editor_property('used_with_skeletal_mesh'), eal.does_asset_exist(root.get_path_name().split('.')[0] + '_NomadicDeploy')))
