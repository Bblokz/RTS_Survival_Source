"""Runs inside Unreal: does the mission's DA_Velbert_Films hold the films of shots.json? Read only.

    bash run_ue.sh check_film_asset.py

The mission builds that asset from shots.json (VelbertMap/mission/content/build.sh). Run it again there after every change of the shots.
"""
import json

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/cinema/"
ASSET = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/DA_Velbert_Films"


def differences(name, film, shots):
    made = film.get_editor_property("shots")
    if len(made) != len(shots["Shots"]):
        return [f"{name}: {len(made)} shots, not {len(shots['Shots'])}"]
    out = []
    for number, (row, want) in enumerate(zip(made, shots["Shots"]), 1):
        have = {"seconds": want["Seconds"], "yaw_start": want["YawStart"], "yaw_end": want["YawEnd"], "pitch_start": want["PitchStart"],
                "pitch_end": want["PitchEnd"], "arm_length_start": want["ArmLengthStart"], "arm_length_end": want["ArmLengthEnd"]}
        wrong = [key for key, value in have.items() if abs(row.get_editor_property(key) - value) > 0.01]
        for key, point in (("focus_start", want["FocusStart"]), ("focus_end", want["FocusEnd"])):
            if (row.get_editor_property(key) - unreal.Vector(point["X"], point["Y"], point["Z"])).length() > 1:
                wrong.append(key)
        if bool(row.get_editor_property("voice_line")) != bool(want["VoiceLine"]):
            wrong.append("voice_line")
        out += [f"{name} shot {number}: {', '.join(wrong)}"] if wrong else []
    return out


def main():
    with open(HERE + "shots.json", encoding="utf-8") as file:
        source = json.load(file)["source"]
    films = {str(key): value for key, value in unreal.load_asset(ASSET).get_editor_property("films").items()}
    wrong = [f"missing: {sorted(set(source) - set(films))}"] if set(source) - set(films) else []
    for name in set(source) & set(films):
        wrong += differences(name, films[name], source[name])
    for text in sorted(wrong):
        unreal.log_warning("[VelbertCinema] " + text)
    unreal.log_warning(f"[VelbertCinema] {len(films)} films in the asset, {len(wrong)} differences")


main()
