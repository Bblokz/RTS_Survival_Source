# Creates DA_SkirmishDifficultyBonuses (USkirmishDifficultyBonusSettings) with the code defaults, if it does not exist.
import unreal

PACKAGE_PATH = "/Game/RTS_Survival/Blueprints/Player/EnemySkirmish"
ASSET_NAME = "DA_SkirmishDifficultyBonuses"
FULL_PATH = PACKAGE_PATH + "/" + ASSET_NAME

if unreal.EditorAssetLibrary.does_asset_exist(FULL_PATH):
    unreal.log("RTS_SKIRMISH_DIFFICULTY_ASSET exists " + FULL_PATH)
else:
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.SkirmishDifficultyBonusSettings)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        ASSET_NAME, PACKAGE_PATH, unreal.SkirmishDifficultyBonusSettings, factory)
    if asset is None:
        unreal.log_error("RTS_SKIRMISH_DIFFICULTY_ASSET create failed " + FULL_PATH)
    else:
        saved = unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
        unreal.log("RTS_SKIRMISH_DIFFICULTY_ASSET created " + FULL_PATH + " saved=" + str(saved))
