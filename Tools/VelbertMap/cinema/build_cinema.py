"""Make shots.json, lines.json, stages.json and the tables of both documents from script_films.py, script_lines.py and script_stages.py.

    python -X utf8 -B build_cinema.py

1. seconds of every line: the recorded length once the line is in the transcript table, an estimate before that;
2. shot lengths: a shot is never shorter than its line (delay + line + 0.4 s) or than its minSeconds;
3. the property text the Unreal import reads (Shots and Settings of PlayCameraTour, MissionWidgetState of a stage);
4. the tables in Docs/Campaign/VelbertCinematics.md and VelbertVoiceLines.md.
"""
import json
import math
import re
from pathlib import Path

import camera as cam
import script_films
import script_lines
import script_stages
import speech

HERE = Path(__file__).resolve().parent
DOCS = cam.ROOT / "Source/Docs/Campaign"
TRANSCRIPTS = Path("D:/Blender/BlenderProjects/BlenderTanks/VoiceLines/Announcer/AAAGerMissions/_CinematicTranscripts.json")
TAIL = 0.4              # FCameraTourMath::VoiceLineTailSeconds
SOUNDS = "/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Velbert"
TEXTS = {"Title", "Subtitle", "Location", "LocationSubtitle", "Date", "MissionTitle", "MissionDescription"}
ENUMS = {"VoiceLinePortrait", "ObjectiveType"}


def load(name):
    return json.loads((HERE / name).read_text(encoding="utf-8"))


def save(name, data):
    (HERE / name).write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")


def ue(value, key=""):
    """Unreal property text, as FProperty::ImportText reads it."""
    if isinstance(value, dict):
        return "(" + ",".join(f"{k}={ue(v, k)}" for k, v in value.items()) + ")"
    if isinstance(value, list):
        return "(" + ",".join(ue(item, key) for item in value) + ")"
    if isinstance(value, str) and key not in ENUMS:
        quoted = json.dumps(value, ensure_ascii=False)
        return f"INVTEXT({quoted})" if key in TEXTS else quoted
    return "None" if value is None else str(value)


def spoken_to_subtitle(text):
    """The advisor's accent taken out again."""
    def plain(match):
        word = speech.PLAIN.get(match[0].lower())
        return match[0] if word is None else word.capitalize() if match[0][0].isupper() else word
    return re.sub(r"[A-Za-z]+", plain, text)


def words(text):
    """(what is recorded, what is on screen); a pair is Russian with its English subtitle."""
    return text if isinstance(text, tuple) else (text, spoken_to_subtitle(text))


def audio(name):
    return f"{SOUNDS}/{name}.{name}"


def make_shots():
    source, board, events = {}, {}, {}
    for name, film in script_films.FILMS.items():
        shots, rows = [], []
        for row in film["shots"]:
            line = row["line"] and script_lines.FILM_LINES[row["line"]]
            points = [{"X": x, "Y": y, "Z": round(cam.height(x, y))} for x, y in row["focus"]]
            (yaw, pitch, arm), (yaw2, pitch2, arm2) = row["cam"]
            shots.append({"FocusStart": points[0], "FocusEnd": points[1], "YawStart": yaw, "YawEnd": yaw2, "PitchStart": pitch, "PitchEnd": pitch2,
                          "ArmLengthStart": arm, "ArmLengthEnd": arm2, "Seconds": row["seconds"], "BlendInSeconds": row["blend"],
                          "RevealRadius": row["reveal"], "Title": row["title"], "Subtitle": row["sub"],
                          "VoiceLine": audio("Velbert_" + row["line"]) if line else None,
                          "VoiceLinePortrait": speech.PORTRAITS[line[0]][0] if line else "None", "VoiceLineDelaySeconds": row["delay"]})
            rows.append({"minSeconds": row["seconds"], "sees": row["sees"], "light": row["light"], "moves": row["moves"], "sound": row["sound"], "music": row["music"],
                         "subject": row["subject"]})
        settings = {"bShowLetterbox": True, "LetterboxHeightFraction": 0.1, "ReturnSeconds": film["back"], "StartSound": None,
                    "bAllowSkipping": True, "bPawnFollowsFocus": True}
        if film["opening"]:
            place, below, date, seconds = film["opening"]
            settings["OpeningTitle"] = {"bShowTitle": True, "Texts": {"Location": place, "LocationSubtitle": below, "Date": date},
                                        "Presentation": {"bFadeFromBlack": True}, "DurationSeconds": seconds}
        source[name] = {"Shots": shots, "Settings": settings}
        board[name] = {"starts": film["starts"], "rows": rows}
        events[name] = film["events"]
    return {"about": "Films of Ger_Velbert for UMissionBase::PlayCameraTour. Made by build_cinema.py from script_films.py, do not edit. source = per film "
                     "the Shots and Settings pins; storyboard = one row per shot for people; events = what the mission does at a second of the film, and "
                     "what must be true after a skip; properties = import text.", "source": source, "storyboard": board, "events": events}


def make_lines():
    entries, films = [], []
    for row in script_lines.LINES:
        for number, (speaker, text) in enumerate(row["variants"]):
            name = "Velbert_" + row["group"] + ("_" + "ABCD"[number] if len(row["variants"]) > 1 else "")
            spoken, subtitle = words(text)
            portrait, wanted = speech.PORTRAITS[speaker]
            entries.append({"id": 0, "name": name, "group": "Velbert_" + row["group"], "section": row["section"], "speaker": speaker,
                            "trigger": row["trigger"], "spoken": spoken, "priority": row["prio"], "cooldownSeconds": row["pause"],
                            "oncePerMatch": row["pause"] == 0, "variantRule": row["rule"], "tone": row["tone"], "wantedPortrait": wanted,
                            "definition": {"Subtitle": subtitle, "Portrait": portrait, "Audio": audio(name), "MapAnchor": row["anchor"],
                                           "Icon": "Warning" if row["warn"] else None}})
    for key, (speaker, text, tone) in script_lines.FILM_LINES.items():
        spoken, subtitle = words(text)
        portrait, wanted = speech.PORTRAITS[speaker]
        places = [(film, i + 1) for film, data in script_films.FILMS.items() for i, shot in enumerate(data["shots"]) if shot["line"] == key]
        assert places and len({i for _, i in places}) == 1, f"{key} belongs to {places}"
        films.append({"id": 0, "name": "Velbert_" + key, "speaker": speaker, "film": [film for film, _ in places], "shot": places[0][1],
                      "spoken": spoken, "subtitle": subtitle, "tone": tone, "wantedPortrait": wanted, "portrait": portrait,
                      "audio": audio("Velbert_" + key)})
    for number, row in enumerate(entries + films, 1):
        row["id"] = number
    return {"about": "Voice lines of Ger_Velbert. Made by build_cinema.py from script_lines.py, do not edit. entries = in-game lines; filmLines = lines the "
                     "films play. spoken = text to record, Subtitle = clean English on screen. seconds is an estimate until the line is recorded. "
                     "wantedPortrait = the portrait still to be made; Portrait = the existing one that stands in for it.",
            "priorities": {"1": "stops the line that is playing", "2": "next in the queue", "3": "back of the queue",
                           "4": "dropped when anything is playing or queued"}, "entries": entries, "filmLines": films}


def film_properties(film):
    return {key: ue(value) for key, value in film.items()}


def stage_properties(stage):
    return {"MissionWidgetState": ue({"MissionTitle": stage["title"], "MissionDescription": stage["description"],
                                      "ObjectiveType": stage["objective"]})}


def recorded():
    if not TRANSCRIPTS.exists():
        return {}
    lines = json.loads(TRANSCRIPTS.read_text(encoding="utf-8"))["lines"]
    return {Path(row["file"]).stem: row["duration"] for row in lines if "/Velbert/" in row["file"].replace("\\", "/")}


def time_lines(lines):
    real = recorded()
    for row in lines["entries"] + lines["filmLines"]:
        row["seconds"] = real.get(row["name"], speech.estimate(row))
        row["recorded"] = row["name"] in real


def fit_shots(shots, lines):
    seconds = {row["audio"]: row["seconds"] for row in lines["filmLines"]}
    for name, film in shots["source"].items():
        for shot, notes in zip(film["Shots"], shots["storyboard"][name]["rows"], strict=True):
            length = notes["minSeconds"]
            if shot["VoiceLine"]:
                length = max(length, math.ceil((shot["VoiceLineDelaySeconds"] + seconds[shot["VoiceLine"]] + TAIL) * 10) / 10)
            shot["Seconds"] = length
        ends = [sum(shot["Seconds"] for shot in film["Shots"][:i]) for i in range(len(film["Shots"]) + 1)]
        for row in shots["events"][name]:
            if isinstance(row["second"], (list, tuple)):
                row["second"] = round(ends[row["second"][1]], 1)


def xyz(point):
    return ", ".join(str(round(value)) for value in point)


def cell(text):
    return str(text).replace("|", "/").replace("\n", " / ")


def film_tables(shots, lines):
    spoken = {row["audio"]: row for row in lines["filmLines"]}
    out, seen = {}, {}
    for name, film in shots["source"].items():
        rows, back = shots["storyboard"][name]["rows"], film["Settings"]["ReturnSeconds"]
        total = sum(shot["Seconds"] for shot in film["Shots"]) + back
        text = [f"**{name}, {total:.1f} s.** Starts: {shots['storyboard'][name]['starts']}.", ""]
        start = 0.0
        for number, (shot, notes) in enumerate(zip(film["Shots"], rows), 1):
            first, last = cam.move(shot, 0), cam.move(shot, shot["Seconds"])
            into = "hard cut" if shot["BlendInSeconds"] == 0 else f"eases over in {shot['BlendInSeconds']:g} s"
            text += [f"**{number}. {start:.1f}-{start + shot['Seconds']:.1f} s ({shot['Seconds']:g} s).** {notes['sees']}", "",
                     f"- Camera: ({xyz(cam.camera(first))}) to ({xyz(cam.camera(last))}). Looks at ({xyz(first[0])}) to"
                     f" ({xyz(last[0])}). Starts with: {into}."]
            if number == 1 and "OpeningTitle" in film["Settings"]:
                title = film["Settings"]["OpeningTitle"]
                text.append(f"- Title card, first {title['DurationSeconds']:g} s: " + " / ".join(title["Texts"].values()))
            if shot["Title"]:
                text.append(f"- Caption: \"{shot['Title']}\"" + (f" / \"{shot['Subtitle']}\"" if shot["Subtitle"] else ""))
            if shot["VoiceLine"]:
                line = spoken[shot["VoiceLine"]]
                text.append(f"- {line['speaker']} (`{line['name']}`, {line['seconds']:g} s, from {shot['VoiceLineDelaySeconds']:g} s):"
                            f" {line['subtitle']}")
            text += [f"- Light: {notes['light']}", f"- Moves: {notes['moves']}", f"- Sound: {notes['sound']} Music: {notes['music']}", ""]
            start += shot["Seconds"]
        text.append(f"Back to the player's view in {back:g} s.")
        if shots["events"][name]:
            text += ["", "| Second | The mission does | After a skip |", "|---|---|---|"]
            text += [f"| {row['second']:g} | {cell(row['do'])} | {cell(row['skip'])} |" for row in shots["events"][name]]
        group = re.match(r"Opening|LieFalls|GunsMove|Column|LieBreaks|Victory|Defeat|Death", name)[0]
        seen.setdefault(group, []).append("\n".join(text))
    for group, parts in seen.items():
        out[group] = "\n\n".join(parts)
    return out


def repeat(row):
    if row["oncePerMatch"]:
        return "once"
    return f"yes, {row['cooldownSeconds']} s apart" if row["cooldownSeconds"] else "yes"


def line_tables(lines):
    out = {"films": ["| Id | Line | Speaker | Film | Exact text to record | On screen | s |", "|---|---|---|---|---|---|---|"]}
    for row in lines["filmLines"]:
        same = row["spoken"] == row["subtitle"]
        out["films"].append(f"| {row['id']} | `{row['name']}` | {row['speaker']} | {' / '.join(row['film'])}, shot {row['shot']} |"
                            f" {cell(row['spoken'])} | {'same' if same else cell(row['subtitle'])} | {row['seconds']:g} |")
    for row in lines["entries"]:
        table = out.setdefault(row["section"], ["| Id | Line | Speaker | Trigger | Exact text to record | On screen | s | Prio | Repeats |",
                                                "|---|---|---|---|---|---|---|---|---|"])
        clean = speech.english(row)
        table.append(f"| {row['id']} | `{row['name']}` | {row['speaker']} | {cell(row['trigger'])} | {cell(row['spoken'])} |"
                     f" {'same' if clean == row['spoken'] else cell(clean)} | {row['seconds']:g} | {row['priority']} | {repeat(row)} |")
    sheet = []
    rows = lines["filmLines"] + lines["entries"]
    for speaker in speech.PACE:
        mine = [row for row in rows if row["speaker"] == speaker]
        sheet.append(f"| {speaker} | {len(mine)} | {sum(row['seconds'] for row in mine) / 60:.1f} | {sum(row['recorded'] for row in mine)} |")
    out["sheet"] = ["| Speaker | Lines | Minutes | Recorded |", "|---|---|---|---|"] + sheet
    directed = [row for row in rows if row["tone"]]
    out["tone"] = ["| Line | Say it |", "|---|---|"] + [f"| `{row['name']}` | {row['tone']} |" for row in directed]
    return {key: "\n".join(value) for key, value in out.items()}


def fill(path, tables):
    text = path.read_text(encoding="utf-8")
    for key, table in tables.items():
        pattern = re.compile(rf"(<!-- begin {key} -->\n).*?(<!-- end {key} -->)", re.S)
        assert len(pattern.findall(text)) == 1, f"{path.name}: marker {key}"
        text = pattern.sub(lambda match: match[1] + table + "\n" + match[2], text)
    path.write_text(text, encoding="utf-8", newline="\n")


def main():
    shots, lines, stages = make_shots(), make_lines(), script_stages.make()
    time_lines(lines)
    fit_shots(shots, lines)
    shots["properties"] = {name: film_properties(film) for name, film in shots["source"].items()}
    for row in stages["stages"]:
        row["properties"] = stage_properties(row)
    save("shots.json", shots)
    save("lines.json", lines)
    save("stages.json", stages)
    fill(DOCS / "VelbertCinematics.md", film_tables(shots, lines))
    fill(DOCS / "VelbertVoiceLines.md", line_tables(lines))
    print("built", len(lines["entries"]) + len(lines["filmLines"]), "lines,", len(shots["source"]), "films,", len(stages["stages"]), "stages")


if __name__ == "__main__":
    main()
