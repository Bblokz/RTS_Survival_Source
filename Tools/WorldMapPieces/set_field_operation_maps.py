# Fills the handmade field map list of the world player controller Blueprint when it is empty (relay and division
# operations pick from it). Leaves a list that already has entries alone.
import unreal

BP_PATH = "/Game/RTS_Survival/WorldCampaign/PlayerGameMode/BP_WorldPlayerController"
FIELD_MAPS = [
    "/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_OreViadukt",
    "/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_DesertFelsentor",
    "/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_BerlinKanal",
]

cls = unreal.load_object(None, BP_PATH + ".BP_WorldPlayerController_C")
cdo = unreal.get_default_object(cls)
settings = cdo.get_editor_property("M_WorldOperationMapSettings")
current = settings.get_editor_property("handmade_field_maps")
if len(current) > 0:
    unreal.log("WORLDPIECE field maps already set (%d), nothing changed" % len(current))
else:
    maps = [unreal.load_asset(path) for path in FIELD_MAPS]
    settings.set_editor_property("handmade_field_maps", maps)
    cdo.set_editor_property("M_WorldOperationMapSettings", settings)
    saved = unreal.EditorAssetLibrary.save_asset(BP_PATH, only_if_is_dirty=False)
    after = cdo.get_editor_property("M_WorldOperationMapSettings").get_editor_property("handmade_field_maps")
    unreal.log("WORLDPIECE field maps set=%d saved=%s" % (len(after), saved))
