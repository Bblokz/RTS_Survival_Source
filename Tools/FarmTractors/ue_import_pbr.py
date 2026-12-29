# Imports the maps of bake_pbr.py over the existing farm tractor textures (same asset paths, so M_FarmTractor and the
# four instances stay as they are). Headless: run_script / -run=pythonscript on this file.
import unreal

SRC = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + "FarmTractors/pbr/"
DEST = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/Tractors/Textures"
TC = unreal.TextureCompressionSettings
SETTINGS = {"D": (True, TC.TC_DEFAULT), "ORM": (False, TC.TC_MASKS), "N": (False, TC.TC_NORMALMAP),
            "Burnt_ORM": (False, TC.TC_MASKS)}


def import_all(src=SRC, suffixes=tuple(SETTINGS)):
    for tractor in ("STZ1", "S65"):
        for suffix in suffixes:
            srgb, compression = SETTINGS[suffix]
            name = "T_Tractor_%s_%s" % (tractor, suffix)
            task = unreal.AssetImportTask()
            task.filename = src + name + ".png"
            task.destination_path = DEST
            task.destination_name = name
            task.automated = True
            task.replace_existing = True
            task.save = False
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
            tex = unreal.load_asset(DEST + "/" + name)
            tex.set_editor_property("srgb", srgb)
            tex.set_editor_property("compression_settings", compression)
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
            if suffix == "N":
                tex.set_editor_property("flip_green_channel", False)
            saved = unreal.EditorLoadingAndSavingUtils.save_packages([tex.get_outermost()], False)
            unreal.log_warning("PBR tractor %s saved=%s" % (name, saved))


if __name__ == "__main__":
    import_all()
