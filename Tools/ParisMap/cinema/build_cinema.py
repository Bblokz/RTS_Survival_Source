"""Refresh everything that follows from the texts and the camera shots. Run it after every edit of the JSON files.

    python -B build_cinema.py

1. seconds of every line: the recorded length once the line is in the transcript table, an estimate before that;
2. shot lengths: a shot is never shorter than its line (delay + line + 0.4 s) or than its minSeconds;
3. the property text the Unreal import reads, written by the same code as Berlin's;
4. the tables in Docs/Campaign/ParisCoopCinematics.md and ParisCoopVoiceLines.md.
"""
import json
import math
import re
import sys
from pathlib import Path

import camera as cam

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(cam.ROOT / "Source/Tools/Multiplayer/coop/berlin/story"))
import check_story as story  # noqa: E402

DOCS = cam.ROOT / "Source/Docs/Campaign"
TRANSCRIPTS = Path("D:/Blender/BlenderProjects/BlenderTanks/VoiceLines/Announcer/AAAGerMissions/_CinematicTranscripts.json")
TAIL = 0.4
# Seconds for the radio chain, plus seconds per English word; from the lengths of the lines already in the game.
PACE = {"Advisor": (1.6, 0.33), "Burrower": (1.6, 0.38), "Harvest crew": (1.6, 0.36)}


def load(name):
    return json.loads((HERE / name).read_text(encoding="utf-8"))


def save(name, data):
    (HERE / name).write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def english(row):
    return row["definition"]["Subtitle"] if "definition" in row else row["subtitle"]


def recorded():
    if not TRANSCRIPTS.exists():
        return {}
    lines = json.loads(TRANSCRIPTS.read_text(encoding="utf-8"))["lines"]
    return {Path(row["file"]).stem: row["duration"] for row in lines if "/Paris/" in row["file"]}


def time_lines(lines):
    real = recorded()
    for row in lines["entries"] + lines["filmLines"]:
        base, word = PACE[row["speaker"]]
        row["seconds"] = real.get(row["name"], round(base + word * len(re.findall(r"[\w'-]+", english(row))), 1))
        row["recorded"] = row["name"] in real


def cuts(shots):
    return {name: cut for name, cut in shots["source"].items() if isinstance(cut, dict) and "Shots" in cut}


def fit_shots(shots, lines):
    seconds = {row["audio"]: row["seconds"] for row in lines["filmLines"]}
    for name, cut in cuts(shots).items():
        for row, notes in zip(cut["Shots"], shots["storyboard"][name], strict=True):
            length = notes["minSeconds"]
            shot = row.get("Shot", {})
            if shot.get("VoiceLine"):
                length = max(length, math.ceil((shot["VoiceLineDelaySeconds"] + seconds[shot["VoiceLine"]] + TAIL) * 10) / 10)
            row["DurationMs"] = round(length * 1000)
            if shot:
                shot["Seconds"] = length


def xyz(point):
    return ", ".join(str(round(value)) for value in point)


def cell(text):
    return str(text).replace("|", "/").replace("\n", " ")


def film_tables(shots, lines):
    spoken = {row["audio"]: row for row in lines["filmLines"]}
    out = {}
    for name, cut in cuts(shots).items():
        total = sum(row["DurationMs"] for row in cut["Shots"]) / 1000
        text = [f"**{total:.1f} s in total.**", ""]
        start = 0.0
        tour = []
        for number, (row, notes) in enumerate(zip(cut["Shots"], shots["storyboard"][name]), 1):
            seconds = row["DurationMs"] / 1000
            text.append(f"**{number}. {row['Part']}, {start:.1f}-{start + seconds:.1f} s ({seconds:g} s).** {notes['sees']}")
            text.append("")
            if row["Part"] == "Tour":
                shot = row["Shot"]
                tour.append(shot)
                first, last = cam.move(shot, 0), cam.move(shot, seconds)
                into = "hard cut" if shot["BlendInSeconds"] == 0 else f"eases over in {shot['BlendInSeconds']:g} s"
                text.append(f"- Camera: ({xyz(cam.camera(first))}) to ({xyz(cam.camera(last))}). Looks at ({xyz(first[0])})"
                            f" to ({xyz(last[0])}). FOV 90. Starts with: {into}.")
                if shot["Title"]:
                    text.append(f"- Caption: \"{shot['Title']}\"" + (f" / \"{shot['Subtitle']}\"" if shot["Subtitle"] else ""))
                if shot.get("VoiceLine"):
                    line = spoken[shot["VoiceLine"]]
                    text.append(f"- {line['speaker']} (`{line['name']}`, {line['seconds']:g} s): {line['subtitle']}")
            if row["Part"] != "Return":
                text += [f"- Moves: {notes['moves']}", f"- Sound: {notes['sound']}", f"- Music: {notes['music']}"]
            else:
                text[-2] += f" {notes['music']}"
                text.pop()
            text.append("")
            start += seconds
        out[name] = "\n".join(text).strip()
    return out


def mark(row):
    """Words that changed after the owner last saw them; take "changed" out of lines.json once they are approved."""
    return f" (**{row['changed']}**)" if row.get("changed") else ""


def line_tables(lines):
    out = {"films": ["| Id | Line | Speaker (portrait) | Film | Spoken text | Subtitle | s |", "|---|---|---|---|---|---|---|"]}
    for row in lines["filmLines"]:
        out["films"].append(f"| {row['id']} | `{row['name']}` | {row['speaker']} (`{row['portrait']}`) | {row['film']}, shot {row['shot']} |"
                            f" {cell(row['spoken'])} | {cell(row['subtitle'])} | {row['seconds']:g} |")
    sections = (("start", ("Orders", "Taken", "Lost", "Contested", "Swallowed")), ("gifts", ("Gift",)), ("hold", ("Hold", "SovietHQDown")),
                ("nests", ("NestWarning", "NestOpen", "NestDead", "Turn", "Nest_HowTo", "GrowthNear")),
                ("growth", ("FirstInfantryLost", "Hazmat", "GrowthOnTanks", "HarvestLosesPost")),
                ("partner", ("Help", "Concorde")), ("metro", ("Metro",)),
                ("finale", ("Arteries", "Artery", "Heart", "Surge", "HarvestRetreat")))
    left = list(lines["entries"])
    for name, starts in sections:
        rows = [row for row in left if row["group"][len("Paris_"):].startswith(starts)]
        left = [row for row in left if row not in rows]
        table = ["| Id | Line | Trigger | Spoken text | Subtitle | s | Prio | Repeat |", "|---|---|---|---|---|---|---|---|"]
        for row in rows:
            repeat = "once" if row["oncePerMatch"] else (f"{row['cooldownSeconds']} s" if row["cooldownSeconds"] else "-" if row["group"] == "Paris_Surge" else "per nest")
            who = "" if row["speaker"] == "Advisor" else f"**{row['speaker']}.** "
            to = "" if row["audience"] == "both" else f" *Heard by: {row['audience']}.*"
            clean = english(row)
            table.append(f"| {row['id']} | `{row['name']}` | {cell(row['trigger'])}.{to} | {who}{cell(row['spoken'])} |"
                         f" {'same' if clean == row['spoken'] else cell(clean)} | {row['seconds']:g} | {row['priority']} | {repeat} |")
        out[name] = table
    assert not left, [row["name"] for row in left]
    sheet = []
    for speaker in PACE:
        rows = [row for row in lines["filmLines"] + lines["entries"] if row["speaker"] == speaker]
        sheet += [f"### {speaker}: {len(rows)} lines, about {sum(row['seconds'] for row in rows) / 60:.1f} minutes", "",
                  "| Done | File | Tone | Text to record |", "|---|---|---|---|"]
        sheet += [f"| {'x' if row['recorded'] else ' '} | `{row['name']}` | {row['tone'] or 'plain'}{mark(row)} | {cell(row['spoken'])} |" for row in rows] + [""]
    out["sheet"] = sheet
    return {key: "\n".join(value).strip() for key, value in out.items()}


def fill(path, tables):
    text = path.read_text(encoding="utf-8")
    for key, table in tables.items():
        pattern = re.compile(rf"(<!-- begin {key} -->\n).*?(<!-- end {key} -->)", re.S)
        assert len(pattern.findall(text)) == 1, f"{path.name}: marker {key}"
        text = pattern.sub(lambda match: match[1] + table + "\n" + match[2], text)
    path.write_text(text, encoding="utf-8", newline="\n")


def main():
    shots, lines, stages = load("shots.json"), load("lines.json"), load("stages.json")
    time_lines(lines)
    fit_shots(shots, lines)
    shots["properties"] = story.properties(shots["source"])
    lines["properties"] = story.cue_properties(lines["entries"])
    for row in stages["stages"]:
        row["properties"] = story.stage_properties(row)
    stages["properties"] = story.properties(stages["manager"])
    save("shots.json", shots)
    save("lines.json", lines)
    save("stages.json", stages)
    fill(DOCS / "ParisCoopCinematics.md", film_tables(shots, lines))
    fill(DOCS / "ParisCoopVoiceLines.md", line_tables(lines))
    print("built", len(lines["entries"]) + len(lines["filmLines"]), "lines,", len(cuts(shots)), "films,", len(stages["stages"]), "stages")


if __name__ == "__main__":
    main()
