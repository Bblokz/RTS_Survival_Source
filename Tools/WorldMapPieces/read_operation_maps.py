# Prints the operation map settings of the world player controller Blueprint (read only).
import unreal

cls = unreal.load_object(None, "/Game/RTS_Survival/WorldCampaign/PlayerGameMode/BP_WorldPlayerController.BP_WorldPlayerController_C")
cdo = unreal.get_default_object(cls)
settings = cdo.get_editor_property("M_WorldOperationMapSettings")
for name in ("enemy_operation_map_source", "enemy_object_procedural_maps", "handmade_enemy_item_maps", "handmade_field_maps", "story_enemy_item_maps"):
    unreal.log("WORLDPIECE %s = %s" % (name, str(settings.get_editor_property(name))))
