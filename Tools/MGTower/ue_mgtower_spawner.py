"""Repoints BTX_GerTwinMG42Pit in RTS_BP_RTSAsyncSpawner (BuildingExpansionMap, BxpPreviewMeshMap) to the MG tower.
Run in the editor (bridge). Prints MGTOWER_SPAWNER lines."""
import unreal

SPAWNER = '/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner'
BXP = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/MGTower/Ger_BXP_GerMGTower.Ger_BXP_GerMGTower_C'
MESH = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/MGTower/Meshes/SM_GerMGTower'
KEY = unreal.BuildingExpansionType.BTX_GER_TWIN_MG42_PIT

bp = unreal.load_asset(SPAWNER)
cdo = unreal.get_default_object(bp.generated_class())
classes = cdo.get_editor_property('BuildingExpansionMap')
meshes = cdo.get_editor_property('BxpPreviewMeshMap')
print('MGTOWER_SPAWNER before', classes.get(KEY), meshes.get(KEY))
new_class = unreal.load_class(None, BXP)
if isinstance(classes.get(KEY), unreal.SoftClassPath) or 'Soft' in type(classes.get(KEY)).__name__:
    classes[KEY] = unreal.SoftClassPath(BXP)
else:
    classes[KEY] = new_class
meshes[KEY] = unreal.load_asset(MESH)
cdo.set_editor_property('BuildingExpansionMap', classes)
cdo.set_editor_property('BxpPreviewMeshMap', meshes)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
cdo = unreal.get_default_object(bp.generated_class())
print('MGTOWER_SPAWNER after', cdo.get_editor_property('BuildingExpansionMap').get(KEY),
      cdo.get_editor_property('BxpPreviewMeshMap').get(KEY),
      'saved', unreal.EditorAssetLibrary.save_loaded_asset(bp, False))
