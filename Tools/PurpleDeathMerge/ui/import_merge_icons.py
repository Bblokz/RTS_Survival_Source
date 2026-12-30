"""Import new Merge textures from Saved/PurpleFaction/merge/ui through the desk."""

from pathlib import Path

import unreal


ASSET_FOLDER = "/Game/RTS_Survival/Units/PurpleDeath/Merge/UI"
ICONS = (
    "T_PDMerge_Merge", "T_PDMerge_BreachFan", "T_PDMerge_BreachFan_Trial", "T_PDMerge_BreachFan_Spent",
    "T_PDMerge_Tripwire", "T_PDMerge_Tripwire_Trial", "T_PDMerge_Tripwire_Spent", "T_PDMerge_Barred",
)


def main():
    saved = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()))
    source_folder = saved / "PurpleFaction" / "merge" / "ui"
    missing = [name for name in ICONS if not (source_folder / (name + ".png")).is_file()]
    if missing:
        raise RuntimeError("Missing Merge icon sources: " + ", ".join(missing))

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name in ICONS:
        asset_path = ASSET_FOLDER + "/" + name
        if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
            continue
        task = unreal.AssetImportTask()
        task.filename = str(source_folder / (name + ".png"))
        task.destination_path = ASSET_FOLDER
        task.destination_name = name
        task.automated = True
        task.replace_existing = False
        task.save = False
        tools.import_asset_tasks([task])
        imported = task.get_objects()
        if len(imported) != 1 or not isinstance(imported[0], unreal.Texture2D):
            raise RuntimeError("Merge icon import failed: " + name)
        texture = imported[0]
        if texture.get_path_name() != asset_path + "." + name:
            raise RuntimeError("Unexpected Merge texture path: " + texture.get_path_name())
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        if not unreal.EditorAssetLibrary.save_loaded_asset(texture):
            raise RuntimeError("Merge icon save failed: " + name)


if __name__ == "__main__":
    main()
