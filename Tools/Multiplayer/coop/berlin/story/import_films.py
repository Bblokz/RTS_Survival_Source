"""Write films.json into DA_CoopBerlin_Films without opening Coop_Berlin. Safe to run again.

Run it with a freshly built editor binary, as a commandlet, while no editor has the asset loaded:
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -unattended -nullrhi
It prints one line, IMPORT_FILMS ok or IMPORT_FILMS FAILED, and saves only when every property was accepted.
"""
import json

import unreal

SOURCE = "D:/UE5Projects/RTS_Survival/Source/Tools/Multiplayer/coop/berlin/story/films.json"
ASSET = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/Films/DA_CoopBerlin_Films"


def main():
    with open(SOURCE, encoding="utf-8") as handle:
        values = json.load(handle)["properties"]
    asset = unreal.load_asset(ASSET)
    if asset is None or asset.get_class().get_name() != "CoopFilmCatalogue":
        return ["cannot load " + ASSET]
    problems = []
    for name, text in values.items():
        problem = unreal.CoopBerlinAuthoring.set_text(asset, name, text)
        if problem:
            problems.append("%s: %s" % (name, problem))
    if not problems and not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        problems.append("save failed; is an editor holding the file?")
    return problems


PROBLEMS = main()
for line in PROBLEMS:
    unreal.log_error("IMPORT_FILMS " + line)
print("IMPORT_FILMS FAILED" if PROBLEMS else "IMPORT_FILMS ok")
