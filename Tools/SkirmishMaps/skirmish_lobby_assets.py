"""Creates (or updates) the skirmish lobby assets: preview texture + map definition of SK_Domruine, and the catalog.

Run in an editor built with the Skirmish classes (USkirmishMapDefinition, USkirmishMapCatalog):
    UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi -unattended
Env SKIRMISH_LOBBY_DRY=1 creates nothing on disk (no save). Saves only the three packages it owns; never the map.
"""
import os

import unreal

PREVIEW_PNG = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/preview/T_SK_Domruine_SkirmishPreview.png"
MAP = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"
DATA = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"          # per-map data folder (named like the map)
TEX_NAME = "T_SK_Domruine_SkirmishPreview"
DEF_NAME = "DA_SK_Domruine_Skirmish"
CATALOG_DIR = "/Game/RTS_Survival/Skirmish"
CATALOG_NAME = "DA_SkirmishMaps"
# World X/Y the preview picture covers (skirmish_preview_capture.py with HALF 33000, then cropped to +-PREVIEW_HALF).
PREVIEW_HALF = float(os.environ.get("SKIRMISH_PREVIEW_HALF_CROPPED", "31500"))
DRY = os.environ.get("SKIRMISH_LOBBY_DRY") == "1"

# x north, y east (MapDesigner/Skirmish/Domruine layout: hq_s, hq_n)
STARTS = [
    ("South court", (-23200.0, -4500.0, 0.0), 0.0),
    ("North court", (23200.0, -4500.0, 0.0), 180.0),
]
TITLE = "DOMRUINE"
DESCRIPTION = ("A roofless cathedral fills the middle of the map: nave, transepts, crypts and a raised choir. "
               "Three vehicle lanes cross the church; the rest is infantry ground through narrow gaps. "
               "The bases stand in the courts south and north.")


def log(msg):
    unreal.log_warning("SKIRMISH_LOBBY_ASSETS " + msg)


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
