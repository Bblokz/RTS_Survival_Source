"""Exports the Zil truck hull, the ammo store and its wreck as reference for the fit in Blender. Saves no asset."""
import unreal
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/vault/ref/'
A = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/AmmoStorageMeshes/'
for p in ('/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/Meshes/SM_Hull_Zil', A + 'SM_Rus_AmmoStorage', A + 'SM_SM_SuppliesCamo_Destroyed'):
    m = unreal.load_asset(p)
    if not m:
        unreal.log_warning('VAULT_HULL missing ' + p)
        continue
    t = unreal.AssetExportTask()
    t.object, t.filename, t.automated, t.prompt, t.replace_identical = m, OUT + p.rsplit('/', 1)[1] + '.fbx', True, False, True
    t.options = unreal.FbxExportOption()
    unreal.log_warning('VAULT_HULL %s %s %s' % (p.rsplit('/', 1)[1], unreal.Exporter.run_asset_export_task(t), m.get_bounding_box()))
