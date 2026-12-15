"""Creates (or updates) the skirmish lobby assets of SK_Wrack: preview texture, map definition, catalog entry
(gh_lobby_assets.py, pointed at this map; 2026-12-12). Run inside the map's throwaway editor (wr_cmd.py <this file>) or

    UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi -unattended

Env SKIRMISH_LOBBY_DRY=1 saves nothing. Saves only the packages it owns and the shared catalog; never the map.
"""
import json
import os

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Wrack/"
PREVIEW_PNG = ROOT + "preview/T_SK_Wrack_SkirmishPreview.png"
MAP = "/Game/RTS_Survival/Maps/Skirmish/SK_Wrack"
DATA = "/Game/RTS_Survival/Maps/Skirmish/SK_Wrack"          # per-map data folder (named like the map)
TEX_NAME = "T_SK_Wrack_SkirmishPreview"
DEF_NAME = "DA_SK_Wrack_Skirmish"
CATALOG_DIR = "/Game/RTS_Survival/Skirmish"
CATALOG_NAME = "DA_SkirmishMaps"
PREVIEW_HALF = 31500.0          # gh_capture.preview covers +-PREVIEW_HALF on X and Y
DRY = os.environ.get("SKIRMISH_LOBBY_DRY") == "1"
LAYOUT = json.load(open(ROOT + "terrain/WR_layout.json"))
# x north, y east; yaw: the HQ faces the wreck
STARTS = [
    ("South shore", tuple(LAYOUT["starts"]["south"]) + (0.0,), 0.0),
    ("North shore", tuple(LAYOUT["starts"]["north"]) + (0.0,), 180.0),
]
TITLE = "WRACK"
DESCRIPTION = ("A battleship lies broken on a dried sea floor between the two bases. Vehicles cross through the two "
               "hull breaks and the hangar doors amidships, where the supply point stands; heavy tanks can also tear "
               "through the hangar plating. The decks, barbettes, gun casemates and the bridge gallery are infantry "
               "ground. On the bow dune a salvage scaffold tower holds two weapon pickups; men reach the stern only "
               "along the fallen mast. The bases stand on the south and north shores.")


def log(msg):
    unreal.log_warning("SKIRMISH_LOBBY_ASSETS " + msg)
    print(msg)


def tools():
    return unreal.AssetToolsHelpers.get_asset_tools()


def save(asset):
    if DRY:
        log("dry: not saving " + asset.get_path_name())
        return
    ok = unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    log("saved %s: %s" % (asset.get_path_name(), ok))


def import_preview():
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", PREVIEW_PNG)
    task.set_editor_property("destination_path", DATA)
    task.set_editor_property("destination_name", TEX_NAME)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    tools().import_asset_tasks([task])
    tex = unreal.load_asset(DATA + "/" + TEX_NAME)
    if tex is None:
        raise RuntimeError("preview import failed")
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("srgb", True)
    save(tex)
    return tex


def load_or_create(name, folder, cls):
    path = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    return tools().create_asset(name, folder, cls, factory)


def make_definition(tex):
    definition = load_or_create(DEF_NAME, DATA, unreal.SkirmishMapDefinition)
    world = unreal.load_asset(MAP)
    definition.set_editor_property("map", world)
    definition.set_editor_property("display_name", TITLE)
    definition.set_editor_property("description", DESCRIPTION)
    definition.set_editor_property("preview_image", tex)
    definition.set_editor_property("preview_world_min", unreal.Vector2D(-PREVIEW_HALF, -PREVIEW_HALF))
    definition.set_editor_property("preview_world_max", unreal.Vector2D(PREVIEW_HALF, PREVIEW_HALF))
    starts = []
    for name, (x, y, z), yaw in STARTS:
        start = unreal.SkirmishStartPosition()
        start.set_editor_property("display_name", name)
        start.set_editor_property("location", unreal.Vector(x, y, z))
        start.set_editor_property("yaw", yaw)
        starts.append(start)
    definition.set_editor_property("start_positions", starts)
    log("definition %s: map %s, %d starts" % (definition.get_path_name(), world.get_path_name() if world else None,
                                              len(starts)))
    save(definition)
    return definition


def make_catalog(definition):
    catalog = load_or_create(CATALOG_NAME, CATALOG_DIR, unreal.SkirmishMapCatalog)
    maps = list(catalog.get_editor_property("maps"))
    if definition not in maps:
        maps.append(definition)
    catalog.set_editor_property("maps", maps)
    log("catalog %s: %s" % (catalog.get_path_name(), [m.get_name() for m in maps]))
    save(catalog)


def main():
    tex = import_preview()
    definition = make_definition(tex)
    make_catalog(definition)
    log("done")


main()
