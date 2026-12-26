"""Check the Paris films, lines and stage texts. Exit code 1 and a list when something is wrong.

    python -B check_cinema.py

Films go through the same rules as Berlin's (check_story.validate_cut, which mirrors FCoopFilmCut::Ready), then through
the map: the camera stays inside the play area, above ground, out of the ruins, and sees its subject.
"""
import re
import sys

import build_cinema as build
import camera as cam

STEP = 0.1
CLEAR = 300                      # cm between the camera and a roof
LETTERBOX = 0.8                  # part of the picture height between the bars
FLOOR = (2900, 3500)             # first floor of the stump, a ring
LAND = 44100                     # half size of the landscape, 14 x 63 m components
OPENING = (45, 70)
Z_SHARE = (0.18, 0.32)
TH = {"the", "this", "that", "then", "than", "they", "them", "these", "those", "their", "there"}
Z = {"ze", "zis", "zat", "zen", "zan", "zey", "zem", "zese", "zose", "zeir", "zere"}
PORTRAITS = {"GermanAnnouncer", "GermanScavengers", "SovietHazmat"}
DESIGN = ["Arrival", "KeepHQs", "ThreeCrowns", "NestFirst", "NestSecond", "NestThird", "SovietsBreak", "MotherNest", "LastMetro"]
problems, notes = [], []


def require(ok, message):
    if not ok:
        problems.append(message)


def ring(data):
    x, y = cam.feature(data, "heart")["at"]
    return [cam.rect((x + dx, y + dy), size) for dx, dy, size in
            ((3000, 0, (1300, 7300)), (-3000, 0, (1300, 7300)), (0, 3000, (7300, 1300)), (0, -3000, (7300, 1300)))]


def solids(data):
    """(id, footprint, low, high) of everything a camera can hit."""
    return ([(name, shape, 0, high) for name, shape, high in cam.blocks(data)]
            + [("first_floor", shape, *FLOOR) for shape in ring(data)])


def hides(eye, focus, walls, skip):
    count = 60
    for i in range(1, count - 2):
        p = [cam.lerp(eye[k], focus[k], i / count) for k in range(3)]
        for name, shape, low, high in walls:
            if name not in skip and low <= p[2] <= high and cam.inside(p, shape):
                return name
    return None


def reveals(tour):
    """FCameraTourMath::GetReveals."""
    out = []
    for i, shot in enumerate(tour):
        radius = shot["RevealRadius"]
        legs = [(shot["FocusStart"], shot["FocusEnd"])] + ([(tour[i - 1]["FocusEnd"], shot["FocusStart"])] if i else [])
        for a, b in legs:
            steps = max(1, -int(-((b["X"] - a["X"]) ** 2 + (b["Y"] - a["Y"]) ** 2) ** 0.5 // radius))
            out += [(cam.lerp(a["X"], b["X"], s / steps), cam.lerp(a["Y"], b["Y"], s / steps), radius) for s in range(steps + 1)]
    return out


def check_view(label, state, circles, half):
    seen = dark = outside = 0
    for sx in (x / 10 for x in range(-10, 11, 2)):
        for sy in (y / 10 * LETTERBOX for y in range(-10, 11, 2)):
            point = cam.ground(state, sx, sy)
            if point is None or max(abs(point[0]), abs(point[1])) > LAND:
                problems.append(f"{label}: sees past the landscape")
                return 0, 0
            seen += 1
            if abs(point[0]) > half[0] or abs(point[1]) > half[1]:
                outside += 1
            elif not any((point[0] - x) ** 2 + (point[1] - y) ** 2 <= r * r for x, y, r in circles):
                dark += 1
    return dark / seen, outside / seen


def check_films(shots, lines, data):
    build.story.SPEAKERS = tuple(PORTRAITS)
    half = data["bounds"]["half_size"]
    walls = solids(data)
    lines_by_audio = {row["audio"]: row for row in lines["filmLines"]}
    used = set()
    for name, cut in build.cuts(shots).items():
        try:
            build.story.validate_cut(cut, None, ("Intro", "Tour", "Return") if name == "Opening" else ("Tour", "Return"))
        except (ValueError, KeyError) as error:
            problems.append(f"{name}: {error!r}")
        story_rows = shots["storyboard"][name]
        require(len(story_rows) == len(cut["Shots"]), f"{name}: storyboard rows")
        require(cut["Settings"]["bAllowSkipping"], f"{name}: cannot be skipped")
        tour = [(row["Shot"], notes_) for row, notes_ in zip(cut["Shots"], story_rows) if row["Part"] == "Tour"]
        poses = [shot for shot, _ in tour]
        circles = reveals(poses)
        worst_dark = worst_out = 0
        for index, (shot, row) in enumerate(tour):
            label = f"{name} tour shot {index + 1}"
            if shot.get("VoiceLine"):
                line = lines_by_audio.get(shot["VoiceLine"])
                require(line is not None, f"{label}: unknown line")
                used.add(shot["VoiceLine"])
                require(line and line["portrait"] == shot["VoiceLinePortrait"], f"{label}: portrait")
                require(line and shot["VoiceLineDelaySeconds"] + line["seconds"] + build.TAIL <= shot["Seconds"] + 1e-6, f"{label}: line does not fit")
            hidden = total = 0
            for step in range(int(shot["Seconds"] / STEP) + 1):
                state = cam.pose(poses, index, step * STEP)
                eye = cam.camera(state)
                at = f"{label} at {step * STEP:.1f} s"
                require(abs(eye[0]) <= half[0] and abs(eye[1]) <= half[1], f"{at}: camera outside the play area {eye}")
                require(abs(state[0][0]) <= half[0] and abs(state[0][1]) <= half[1], f"{at}: focus outside")
                require(eye[2] >= 1500, f"{at}: camera too low")
                for block, shape, low, high in walls:
                    if low - CLEAR <= eye[2] <= high + CLEAR and cam.inside(eye, shape):
                        problems.append(f"{at}: camera inside {block}")
                if step * STEP >= shot["BlendInSeconds"]:
                    total += 1
                    hidden += hides(eye, state[0], walls, row["subject"]) is not None
                if step % 10 == 0:
                    dark, out = check_view(at, state, circles, half)
                    worst_dark, worst_out = max(worst_dark, dark), max(worst_out, out)
            require(hidden <= 0.1 * total, f"{label}: subject hidden {hidden}/{total} of the time")
        require(worst_dark <= 0.05, f"{name}: {worst_dark:.0%} of a frame lies in the fog")
        seconds = sum(row["DurationMs"] for row in cut["Shots"]) / 1000
        notes.append(f"{name:14s} {seconds:5.1f} s, fogged {worst_dark:.0%}, beyond the play area up to {worst_out:.0%} of a frame")
        if name == "Opening":
            require(OPENING[0] <= seconds <= OPENING[1], f"opening is {seconds} s")
    require(used == set(lines_by_audio), f"film lines without a shot: {set(lines_by_audio) - used}")
    require(shots["properties"] == build.story.properties(shots["source"]), "shots.json: run build_cinema.py")


def check_lines(lines):
    rows = lines["entries"] + lines["filmLines"]
    for key in ("id", "name"):
        values = [row[key] for row in rows]
        require(len(values) == len(set(values)), f"{key} is not unique")
    require([row["id"] for row in rows] == list(range(1, len(rows) + 1)), "ids are not 1..n")
    texts = [row["spoken"] for row in rows]
    require(len(texts) == len(set(texts)), "two lines have the same text")
    count = {"th": 0, "z": 0}
    for row in rows:
        name, text, clean = row["name"], row["spoken"], build.english(row)
        words = re.findall(r"[a-z']+", text.lower())
        portrait = row["definition"]["Portrait"] if "definition" in row else row["portrait"]
        audio = row["definition"]["Audio"] if "definition" in row else row["audio"]
        require(portrait in PORTRAITS, f"{name}: portrait")
        require(audio.endswith(f"/Paris/{name}.{name}"), f"{name}: audio path")
        require(bool(clean) and not re.search("[а-яё]", clean, re.I), f"{name}: subtitle must be English")
        require(not re.search(r"\b(ze|zis|zat|zey|und|vill|zh\w*)\b", clean.lower()), f"{name}: accent in the subtitle")
        require("zh" not in text.lower(), f"{name}: zh spelling")
        require(1 <= row["seconds"] <= 13, f"{name}: {row['seconds']} s")
        if "definition" in row:
            require(row["priority"] in (1, 2, 3, 4) and row["cooldownSeconds"] >= 0 and row["trigger"], f"{name}: play rules")
        if row["speaker"] == "Advisor":
            kinds = ["z" if w in Z else "th" for w in words if w in Z | TH]
            for kind in kinds:
                count[kind] += 1
            require("zz" not in "".join("z" if k == "z" else "t" for k in kinds), f"{name}: two z words in a row")
            require(words[0] not in Z, f"{name}: starts with a z word")
        else:
            require(not set(words) & Z, f"{name}: only the advisor has the accent")
    share = count["z"] / (count["z"] + count["th"])
    require(Z_SHARE[0] <= share <= Z_SHARE[1], f"z share {share:.0%}")
    require(lines["properties"] == build.story.cue_properties(lines["entries"]), "lines.json: run build_cinema.py")
    notes.append(f"{len(rows)} lines, {sum(row['seconds'] for row in rows) / 60:.1f} minutes, z on {share:.0%} of the advisor's th-words")


def check_stages(stages):
    rows = stages["stages"]
    require([row["suffix"] for row in rows] == DESIGN, "stage list")
    require([row["id"] for row in rows] == list(range(1, 10)), "stage ids")
    for row in rows:
        require(row["package"].endswith("/COOP/Coop_Paris/Stages/Mission_CoopParis_" + row["suffix"]), f"{row['suffix']}: package")
        require(row["title"] and row["description"], f"{row['suffix']}: text")
        require(row["properties"] == build.story.stage_properties(row), f"{row['suffix']}: run build_cinema.py")
        for live in row["liveTexts"]:
            text = live["description"]
            require(text.count("{") == text.count("}") and len(re.findall(r"<Text_\w+>", text)) == text.count("</>"), f"{row['suffix']}: {text}")


def main():
    data = cam.layout()
    shots, lines, stages = (build.load(name) for name in ("shots.json", "lines.json", "stages.json"))
    check_films(shots, lines, data)
    check_lines(lines)
    check_stages(stages)
    print("\n".join(notes))
    unique = list(dict.fromkeys(problems))
    print("\n".join("PROBLEM " + text for text in unique[:60]) or "Paris cinema data OK")
    return 1 if unique else 0


if __name__ == "__main__":
    sys.exit(main())
