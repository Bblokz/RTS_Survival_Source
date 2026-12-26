"""Makes the mission content of Coop_Paris. Safe to run again: it only writes its own assets in Coop_Paris/.

    bash mission_cmd.sh content -run=pythonscript -script=<this file>

Texts, films and lines come from ../cinema/*.json, which build_cinema.py writes. Prints PARIS_CONTENT ok or FAILED.
"""
import json
import re

import unreal

BASE = "D:/UE5Projects/RTS_Survival/"
CINEMA = BASE + "Source/Tools/ParisMap/cinema/"
ROOT = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris"
FLAG = "/Game/RTS_Survival/Blueprints/Environment/Berlin/LeitturmRelay/BP_Berlin_RelayFlag"
PREVIEW = BASE + "Saved/Paris/mission/T_CoopPreview.png"
NATIVE = "/Script/RTS_Survival."
A = unreal.CoopBerlinAuthoring
E = unreal.EditorAssetLibrary
PROBLEMS = []
# The circle of a crown: 12 m, 12 s, no supply trucks, and the Soviets may take it back.
CROWN = {"InitialOwningPlayer": "2", "EnemyDirector": "DirectorOfHarvest", "bEnemyCanCapture": "True",
         "CaptureRadius": "1200", "CaptureDuration": "12", "bRunsSupplies": "False"}


def read(name):
    with open(CINEMA + name, encoding="utf-8") as handle:
        return json.load(handle)


def put(target, path, text):
    problem = A.set_text(target, path, text)
    if problem:
        PROBLEMS.append("%s.%s: %s" % (target.get_name(), path, problem))


def save(path):
    if not E.save_asset(path, False):
        PROBLEMS.append("not saved: " + path)


def data_asset(path, kind):
    if E.does_asset_exist(path):
        return unreal.load_asset(path)
    folder, name = path.rsplit("/", 1)
    factory = unreal.DataAssetFactory()
    native = unreal.load_class(None, NATIVE + kind)
    factory.set_editor_property("data_asset_class", native)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, native, factory)
    if asset is None:
        PROBLEMS.append("not made: " + path)
    return asset


def fill(path, kind, values):
    asset = data_asset(path, kind)
    if asset is None:
        return
    for name, text in values.items():
        put(asset, name, text)
    save(path)


def recorded(values):
    """A film shot points hard at its voice line, so a line without a recording must be left out; the game then shows its
    text. Run this script again after the recordings are imported."""
    def keep(match):
        return match.group(0) if E.does_asset_exist(match.group(1).split(".")[0]) else ""
    return {name: re.sub(r'VoiceLine="([^"]+)",?', keep, text) for name, text in values.items()}


def cues():
    """The game shows an unrecorded film line as text from the same catalogue, so the film lines go in with the others."""
    story = read("lines.json")
    rows = ['(%d,(Subtitle=INVTEXT(%s),Portrait="%s",Audio="%s",MapAnchor=None,Icon=None))' % (
        line["id"], json.dumps(line["subtitle"], ensure_ascii=False), line["portrait"], line["audio"])
        for line in story["filmLines"]]
    entries = story["properties"]["Entries"]
    return {**story["properties"], "Entries": entries[:-1] + "," + ",".join(rows) + ")"}


def stages():
    story = read("stages.json")
    classes = []
    for row in story["stages"]:
        kind = A.make_blueprint(row["package"], unreal.load_class(None, NATIVE + "CoopParisStage"))
        for name, text in row["properties"].items():
            put(kind, name, text)
        save(row["package"])
        classes.append((kind, row["properties"]))
    return classes


def manager(classes):
    path = ROOT + "/BP_CoopParisMissionManager"
    kind = A.make_blueprint(path, unreal.load_class(None, NATIVE + "CoopParisMissionManager"))
    defaults = unreal.get_default_object(kind)
    put(defaults, "Missions", "()")
    for stage, values in classes:
        entry = A.add_instanced(defaults, "Missions", stage)
        if entry is None:
            PROBLEMS.append("stage not listed: " + stage.get_name())
            continue
        for name, text in values.items():
            put(entry, name, text)
    save(path)


def crown():
    path = ROOT + "/BP_CoopParis_Crown"
    if not E.does_asset_exist(path):
        E.duplicate_asset(FLAG, path)
    kind = unreal.load_class(None, "%s.%s_C" % (path, path.rsplit("/", 1)[1]))
    if kind is None:
        PROBLEMS.append("no crown")
        return
    for name, text in CROWN.items():
        put(kind, "SupplyPointSettings." + name, text)
    save(path)


def preview():
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = PREVIEW, ROOT, "T_CoopPreview"
    task.automated, task.replace_existing, task.save = True, True, False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(ROOT + "/T_CoopPreview")
    if texture is None:
        PROBLEMS.append("no preview picture")
        return
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    save(ROOT + "/T_CoopPreview")


def main():
    fill(ROOT + "/DataAssets/DA_CoopParis", "CoopParisData", {})
    fill(ROOT + "/DataAssets/DA_CoopParis_Cues", "CoopCueCatalogue", cues())
    fill(ROOT + "/DataAssets/DA_CoopParis_Films", "CoopParisFilmCatalogue", recorded(read("shots.json")["properties"]))
    count = A.get_text(unreal.load_asset(ROOT + "/DataAssets/DA_CoopParis_Cues"), "Entries").count("Subtitle=")
    unreal.log_warning("PARIS_CONTENT cues %d" % count)
    manager(stages())
    crown()
    preview()
    for line in PROBLEMS:
        unreal.log_warning("PARIS_CONTENT problem " + line[:400])
    unreal.log_warning("PARIS_CONTENT " + ("FAILED %d" % len(PROBLEMS) if PROBLEMS else "ok"))


main()
