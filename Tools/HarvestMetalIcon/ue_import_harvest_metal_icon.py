"""Imports T_AB_HarvestMetal and maps it on Command_HarvestMetal in the animated icon catalog (editor python;
needs the C++ build with ERTSVerticalAnimatedIcon::Command_HarvestMetal).

Texture: Saved/HarvestMetalIcon/out/T_AB_HarvestMetal.png -> /Game/RTS_Survival/Textures/GameUI/ActionUI/, with the
texture settings of T_AB_Harvest. Catalog: DA_VeticalAnim_Icons (the one Project Settings > Animated Icons names) gets
a Command_HarvestMetal entry copied from Command_HarvestResource with the new texture. Idempotent.
"""
import unreal

SOURCE = "D:/UE5Projects/RTS_Survival/Saved/HarvestMetalIcon/out/T_AB_HarvestMetal.png"
FOLDER = "/Game/RTS_Survival/Textures/GameUI/ActionUI"
NAME = "T_AB_HarvestMetal"
TEMPLATE = FOLDER + "/T_AB_Harvest"
CATALOG = "/Game/RTS_Survival/Blueprints/GameUI/PooledUI/Data/DA_VeticalAnim_Icons"
COPIED_SETTINGS = ("compression_settings", "lod_group", "mip_gen_settings", "srgb", "never_stream", "filter")
LOG = "[HarvestMetalIcon] "

task = unreal.AssetImportTask()
task.filename = SOURCE
task.destination_path = FOLDER
task.destination_name = NAME
task.automated = True
task.replace_existing = True
task.save = False
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
texture = unreal.load_asset(FOLDER + "/" + NAME)
template = unreal.load_asset(TEMPLATE)
if texture is None or template is None:
    raise RuntimeError("import failed for " + NAME)
for prop in COPIED_SETTINGS:
    texture.set_editor_property(prop, template.get_editor_property(prop))
unreal.log(LOG + "SAVED_TEXTURE %s" % unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False))

catalog = unreal.load_asset(CATALOG)
definitions = catalog.get_editor_property("icon_definitions")
harvest = definitions[unreal.RTSVerticalAnimatedIcon.COMMAND_HARVEST_RESOURCE]
metal = unreal.RTSVerticalAnimatedIconDefinition()
metal.set_editor_property("texture", texture)
for prop in ("display_size", "tint", "default_animation_settings"):
    metal.set_editor_property(prop, harvest.get_editor_property(prop))
definitions[unreal.RTSVerticalAnimatedIcon.COMMAND_HARVEST_METAL] = metal
catalog.set_editor_property("icon_definitions", definitions)
unreal.log(LOG + "SAVED_CATALOG %s" % unreal.EditorAssetLibrary.save_loaded_asset(catalog, only_if_is_dirty=False))
for key in catalog.get_editor_property("icon_definitions").keys():
    if "HARVEST" in str(key):
        entry = catalog.get_editor_property("icon_definitions")[key]
        unreal.log(LOG + "ENTRY %s %s %s" % (key, entry.get_editor_property("texture"),
                                             entry.get_editor_property("display_size")))
