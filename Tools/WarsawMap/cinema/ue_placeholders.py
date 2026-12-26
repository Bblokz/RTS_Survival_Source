"""Runs inside Unreal: a silent sound of the right length for every line that is not recorded, and the subtitle tables.

    bash run_ue.sh ue_placeholders.py

Makes  .../AAAGerMissions/Warsaw/<line>                       silent SoundWaves; a recorded sound is never touched
       .../Maps/GerMissions/Ger_Warschau/DT_WarsawTranscripts  the words of every line with their times
       .../Maps/GerMissions/Ger_Warschau/CDT_WarsawTranscripts the game's own transcript table plus that one
Then it lets Unreal read the import text of every film and stage. Report: Saved/Warsaw/cinema/placeholders.json.
"""
import json
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_cinema as build  # noqa: E402
import speech  # noqa: E402

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/cinema"
SILENT = OUT + "/silent"
MAP_DATA = "/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau"
GAME_TABLE = "/Game/RTS_Survival/Sounds/VoiceLines/DT_CinematicTranscripts"
SOUND_CLASS = "RTS_SClass_CinematicAndTransmissions"
ASSETS, TOOLS = unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools()
report = {"imported": 0, "kept": 0, "recorded": [], "rows": 0, "errors": []}


def error(text):
    report["errors"].append(text)
    unreal.log_warning("[WarsawCinema] ERROR " + text)


def save(path):
    if not ASSETS.save_asset(path, only_if_is_dirty=False):
        error("not saved: " + path)


def is_ours(wave):
    source = wave.get_editor_property("asset_import_data").get_first_filename()
    return "warsaw/cinema/silent" in source.replace("\\", "/").lower()


def sound_class():
    found = [data for data in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_class(
        unreal.TopLevelAssetPath("/Script/Engine", "SoundClass")) if str(data.asset_name) == SOUND_CLASS]
    if len(found) != 1:
        error(f"{len(found)} sound classes named {SOUND_CLASS}")
        return None
    return found[0].get_asset()


def import_silence(rows):
    os.makedirs(SILENT, exist_ok=True)
    tasks, todo, used_class = [], [], sound_class()
    for row in rows:
        path = speech.audio(row).split(".")[0]
        wave = unreal.load_asset(path) if ASSETS.does_asset_exist(path) else None
        if wave and not is_ours(wave):
            report["recorded"].append(row["name"])
            continue
        if wave and abs(wave.get_editor_property("duration") - row["seconds"]) < 0.01:
            report["kept"] += 1
            continue
        speech.write_silence(f"{SILENT}/{row['name']}.wav", row["seconds"])
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = f"{SILENT}/{row['name']}.wav", path.rsplit("/", 1)[0], row["name"]
        task.automated, task.replace_existing, task.save = True, True, False
        tasks.append(task)
        todo.append((path, row))
    TOOLS.import_asset_tasks(tasks)
    for path, row in todo:
        wave = unreal.load_asset(path)
        if not wave:
            error("import made nothing: " + path)
            continue
        wave.set_editor_property("sound_class_object", used_class)
        save(path)
        report["imported"] += 1
        if abs(wave.get_editor_property("duration") - row["seconds"]) > 0.01:
            error(f"{row['name']}: {wave.get_editor_property('duration')} s instead of {row['seconds']}")


def make(name, cls, factory):
    path = f"{MAP_DATA}/{name}"
    if ASSETS.does_asset_exist(path):
        return unreal.load_asset(path)
    factory.set_editor_property("struct", unreal.load_object(None, "/Script/RTS_Survival.CinematicTranscriptRow"))
    return TOOLS.create_asset(name, MAP_DATA, cls, factory)


def names(table):
    return {str(name) for name in unreal.DataTableFunctionLibrary.get_data_table_row_names(table)}


def fill_tables(rows):
    table = make("DT_WarsawTranscripts", unreal.DataTable, unreal.DataTableFactory())
    data = [{"Name": row["name"], "VoiceLine": speech.audio(row), "SpeakerOverride": "" if row["speaker"] == "Advisor" else row["speaker"],
             "Sentences": speech.sentences(row)} for row in rows if not row["recorded"]]
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(data)):
        error("the transcript table was not filled")
        return
    report["rows"] = len(names(table))
    if names(table) != {row["Name"] for row in data}:
        error("the transcript table has other rows than the lines")
    words = unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table).count("StartSeconds")
    if words != sum(len(part["Words"]) for row in data for part in row["Sentences"]):
        error(f"the transcript table has {words} words")
    save(f"{MAP_DATA}/DT_WarsawTranscripts")
    both = make("CDT_WarsawTranscripts", unreal.CompositeDataTable, unreal.CompositeDataTableFactory())
    game = unreal.load_asset(GAME_TABLE)
    both.set_editor_property("parent_tables", [game, table])
    if names(both) != names(game) | names(table):
        error(f"the joined table has {len(names(both))} rows, not {len(names(game) | names(table))}")
    report["joined_rows"] = len(names(both))
    save(f"{MAP_DATA}/CDT_WarsawTranscripts")


def read_import_text(shots, stages):
    """import_text raises when Unreal does not understand the text."""
    for name, film in shots["source"].items():
        for number, shot in enumerate(film["Shots"], 1):
            made = unreal.MissionCameraTourShot()
            made.import_text(build.ue(shot))
            voice = made.get_editor_property("voice_line")
            if bool(voice) != bool(shot["VoiceLine"]) or abs(made.get_editor_property("seconds") - shot["Seconds"]) > 1e-3:
                error(f"{name} shot {number}: Unreal read something else")
            if voice and shot["VoiceLineDelaySeconds"] + voice.get_editor_property("duration") + build.TAIL > shot["Seconds"] + 0.01:
                error(f"{name} shot {number}: the sound is longer than the shot")
            if shot["Title"] != str(made.get_editor_property("title")):
                error(f"{name} shot {number}: title")
        settings = unreal.MissionCameraTourSettings()
        settings.import_text(build.ue(film["Settings"]))
        if not settings.get_editor_property("pawn_follows_focus") or not settings.get_editor_property("allow_skipping"):
            error(f"{name}: Unreal read other settings")
        title = settings.get_editor_property("opening_title")
        if title.get_editor_property("show_title") != ("OpeningTitle" in film["Settings"]):
            error(f"{name}: opening title")
    for stage in stages["stages"]:
        state = unreal.MissionWidgetState()
        state.import_text(stage["properties"]["MissionWidgetState"])
        if str(state.get_editor_property("mission_title")) != stage["title"]:
            error(f"{stage['suffix']}: title")
    report["films_read"], report["stages_read"] = len(shots["source"]), len(stages["stages"])


def main():
    lines = build.load("lines.json")
    rows = lines["entries"] + lines["filmLines"]
    try:
        import_silence(rows)
        fill_tables(rows)
        read_import_text(build.load("shots.json"), build.load("stages.json"))
    except Exception as problem:  # noqa: BLE001 - the report must be written whatever happens
        error(repr(problem))
    with open(OUT + "/placeholders.json", "w", encoding="utf-8") as out:
        json.dump(report, out, indent=2)
    unreal.log_warning("[WarsawCinema] " + json.dumps(report))


main()
