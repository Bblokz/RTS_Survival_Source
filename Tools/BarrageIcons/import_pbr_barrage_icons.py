"""Imports the PBR action icons (pbr_icon_compose.py output, copied into Icons/) over the existing textures.

Every Icons/<TextureName>.png replaces the texture asset of the same name under ActionUI (searched recursively), in
place, so data tables (Buttons_DataTableb, DA_BehaviourUI, ...) keep their references. A PNG without a matching asset
is reported and skipped; nothing new is created.
Settings: UI texture group, BC7, no mips, never stream, sRGB (the old icons were World/Default).

Run headless (Development editor, no DebugGame lock). Nothing else may hold the .uasset files open (error 32 on save:
the user's editor or a -game run that loaded the action UI):
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script="<this file>" -unattended -nullrhi -nosplash -nosound
Optional env ICON_FILTER=<substr>[,<substr>...] limits the run to PNG names containing any of them;
ICON_ROOT=<content path> searches another folder (e.g. /Game/RTS_Survival/Textures/GameUI/Behaviours).
"""
import os
import unreal

ROOT = os.environ.get("ICON_ROOT", "/Game/RTS_Survival/Textures/GameUI/ActionUI")   # behaviours: .../GameUI/Behaviours
PNG_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Icons")


def existing_textures():
    out = {}
    for p in unreal.EditorAssetLibrary.list_assets(ROOT, recursive=True):
        pkg = p.split(".")[0]
        out[pkg.rsplit("/", 1)[1]] = pkg
    return out


def main():
    flt = [x for x in os.environ.get("ICON_FILTER", "").split(",") if x]
    known = existing_textures()
    tasks = []
    for f in sorted(os.listdir(PNG_DIR)):
        if not f.endswith(".png") or (flt and not any(x in f for x in flt)):
            continue
        name = f[:-4]
        if name not in known:
            unreal.log_error(f"PBR_ICONS no existing texture named {name} under {ROOT}; skipped")
            continue
        t = unreal.AssetImportTask()
        t.filename = os.path.join(PNG_DIR, f)
        t.destination_path = known[name].rsplit("/", 1)[0]
        t.destination_name = name
        t.replace_existing = True
        t.replace_existing_settings = False
        t.automated = True
        t.save = False
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for t in tasks:
        path = f"{t.destination_path}/{t.destination_name}"
        tex = unreal.load_asset(path)
        if not tex:
            unreal.log_error(f"PBR_ICONS import failed {path}")
            continue
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property("never_stream", True)
        tex.set_editor_property("srgb", True)
        ok = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
        unreal.log(f"BARRAGE_ICONS {path} {tex.blueprint_get_size_x()}x{tex.blueprint_get_size_y()} saved={ok}")


main()
