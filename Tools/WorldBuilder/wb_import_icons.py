"""Imports the pictures of wb_icons.sh as /Game/RTS_Survival/WorldBuilder/Icons/T_WB_*. Run in the throwaway editor
(wb_cmd.py), then rebuild the catalog with wb_catalog_build.build(), which links them. build_buttons() imports the pictures of
the editor's buttons (EditorIcons/Icons); the widget loads those by name."""
import glob
import os

import unreal

SOURCE = "D:/UE5Projects/RTS_WorldBuilder/Saved/WorldBuilder/icons"
BUTTONS = "D:/UE5Projects/RTS_WorldBuilder/Source/Tools/WorldBuilder/EditorIcons/Icons"
FOLDER = "/Game/RTS_Survival/WorldBuilder/Icons"
# Apart from the pictures of the catalog, so that a new object called ramp cannot overwrite a button.
BUTTON_FOLDER = "/Game/RTS_Survival/WorldBuilder/EditorIcons"


def build(prefix=""):
    """prefix: start of the names, for example unit_, to import only those."""
    return import_pictures(SOURCE, FOLDER, prefix, unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)


def build_buttons(prefix=""):
    """prefix: start of the names, for example Triggers. With mips: a button draws its 128 px picture at 32 to 80 px, which has ragged edges without them."""
    return import_pictures(BUTTONS, BUTTON_FOLDER, prefix, unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)


def import_pictures(source, folder, prefix, mips):
    tasks = []
    for picture in sorted(glob.glob(source + "/T_WB_" + prefix + "*.png")):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", picture)
        task.set_editor_property("destination_path", folder)
        task.set_editor_property("destination_name", os.path.splitext(os.path.basename(picture))[0])
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", False)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    saved = 0
    for task in tasks:
        texture = unreal.load_asset("%s/%s" % (folder, task.get_editor_property("destination_name")))
        if not texture:
            continue
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        texture.set_editor_property("mip_gen_settings", mips)
        # The import takes a mostly blue picture for a normal map.
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        texture.set_editor_property("srgb", True)
        texture.set_editor_property("never_stream", True)
        saved += int(unreal.EditorAssetLibrary.save_loaded_asset(texture, False))
    print("imported %d of %d pictures" % (saved, len(tasks)))
    return saved
