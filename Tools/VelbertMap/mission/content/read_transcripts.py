"""Read-only: the subtitle tables and the silent sounds as they lie on the disk, against cinema/lines.json. Run it in a process of its own after ue_placeholders.py."""
import json
import os
import re
import sys
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/../../cinema"]
import speech                  # noqa: E402
import ue                      # noqa: E402

FOLDER = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/"
CHANGED = ("Velbert_Column_Warning", "Velbert_Break_Shot", "Velbert_Plane_Row_A", "Velbert_Salvo_Lie_B")


def words(value):
    """The spoken words, from our own rows or from the import text that Unreal writes for a list of structures."""
    if isinstance(value, str):
        return [word.replace('\\"', '"') for word in re.findall(r'Text="((?:[^"\\]|\\.)*)"', value)]
    if isinstance(value, dict):
        return [value["Text"]] if "Text" in value else words(value["Words"])
    return [word for part in value for word in words(part)]


def main():
    with open(HERE + "/../../cinema/lines.json", encoding="utf-8") as handle:
        lines = json.load(handle)
    expected = {row["name"]: row for row in lines["entries"] + lines["filmLines"] if not row["recorded"]}
    # A joined table cannot be written out as JSON; its rows are compared by name.
    table = unreal.load_asset(FOLDER + "DT_VelbertTranscripts")
    rows = {row["Name"]: row for row in json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))}
    if set(rows) != set(expected):
        ue.problem("rows differ: %s" % sorted(set(rows) ^ set(expected))[:6])
    for name in sorted(set(rows) & set(expected)):
        if words(rows[name]["Sentences"]) != words(speech.sentences(expected[name])):
            ue.problem("%s has other words: %s" % (name, " ".join(words(rows[name]["Sentences"]))[:200]))
        wave = unreal.load_asset(speech.audio(expected[name]).split(".")[0])
        if not wave or abs(wave.get_editor_property("duration") - expected[name]["seconds"]) > 0.01:
            ue.problem("%s: the sound is missing or has another length" % name)
    for name in sorted(set(CHANGED) & set(rows)):
        ue.log("read back %s: %s" % (name, " ".join(words(rows[name]["Sentences"]))[:200]))
    joined = {str(name) for name in unreal.DataTableFunctionLibrary.get_data_table_row_names(unreal.load_asset(FOLDER + "CDT_VelbertTranscripts"))}
    if not set(expected) <= joined:
        ue.problem("the joined table lacks %s" % sorted(set(expected) - joined)[:6])
    ue.log("read back %d rows, %d in the joined table" % (len(rows), len(joined)))


try:
    main()
except Exception:
    ue.problem(traceback.format_exc())
ue.finish("transcripts")
