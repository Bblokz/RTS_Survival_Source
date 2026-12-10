"""Maps T_AB_ReturnCargo on Command_ReturnCargo in the animated icon catalog (editor python; needs the C++ build with
ERTSVerticalAnimatedIcon::Command_ReturnCargo).

The hover cursor shows it when a selected harvester with cargo hovers a drop-off building that takes it
(FHoverCommandPrediction). Catalog: DA_VeticalAnim_Icons gets a Command_ReturnCargo entry copied from
Command_HarvestResource with the action button's texture. Idempotent.
"""
import unreal

TEXTURE = "/Game/RTS_Survival/Textures/GameUI/ActionUI/T_AB_ReturnCargo"
CATALOG = "/Game/RTS_Survival/Blueprints/GameUI/PooledUI/Data/DA_VeticalAnim_Icons"
LOG = "[ReturnCargoIcon] "

texture = unreal.load_asset(TEXTURE)
catalog = unreal.load_asset(CATALOG)
if texture is None or catalog is None:
    raise RuntimeError("missing texture or catalog")
if not hasattr(unreal.RTSVerticalAnimatedIcon, "COMMAND_RETURN_CARGO"):
    raise RuntimeError("editor runs a build without Command_ReturnCargo")

definitions = catalog.get_editor_property("icon_definitions")
harvest = definitions[unreal.RTSVerticalAnimatedIcon.COMMAND_HARVEST_RESOURCE]
entry = unreal.RTSVerticalAnimatedIconDefinition()
entry.set_editor_property("texture", texture)
for prop in ("display_size", "tint", "default_animation_settings"):
    entry.set_editor_property(prop, harvest.get_editor_property(prop))
definitions[unreal.RTSVerticalAnimatedIcon.COMMAND_RETURN_CARGO] = entry
catalog.set_editor_property("icon_definitions", definitions)
unreal.log(LOG + "SAVED_CATALOG %s" % unreal.EditorAssetLibrary.save_loaded_asset(catalog, only_if_is_dirty=False))
saved = catalog.get_editor_property("icon_definitions")[unreal.RTSVerticalAnimatedIcon.COMMAND_RETURN_CARGO]
unreal.log(LOG + "ENTRY %s %s" % (saved.get_editor_property("texture"), saved.get_editor_property("display_size")))
