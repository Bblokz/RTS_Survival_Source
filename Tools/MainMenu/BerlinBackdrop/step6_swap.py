"""Step 6: put the Berlin copy at the StartGame path every config, test and UI points to.

Deletes the old StartGame map (back it up first: Saved/MenuBerlin/backup) and saves the open copy as StartGame.
Then open StartGame and delete the copy (delete_asset). Refuses unless the open map is the copy; never touches Ger_Berlin.
"""
import unreal

COPY = "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame_Berlin"
TARGET = "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame"

world = unreal.EditorLevelLibrary.get_editor_world()
if world.get_outermost().get_name() != COPY:
    raise RuntimeError("open map is %s, not the copy" % world.get_outermost().get_name())

registry = unreal.AssetRegistryHelpers.get_asset_registry()
options = unreal.AssetRegistryDependencyOptions()
print("referencers of old StartGame:", registry.get_referencers(TARGET, options))

if unreal.EditorAssetLibrary.does_asset_exist(TARGET):
    if not unreal.EditorAssetLibrary.delete_asset(TARGET):
        raise RuntimeError("could not delete old StartGame")
print("old StartGame deleted")
if not unreal.EditorLoadingAndSavingUtils.save_map(world, TARGET):
    raise RuntimeError("save as StartGame failed")
world = unreal.EditorLevelLibrary.get_editor_world()
print("open map now:", world.get_outermost().get_name())
dirty = [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()]
print("dirty maps:", dirty)
