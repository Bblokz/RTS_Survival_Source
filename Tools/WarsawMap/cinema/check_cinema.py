"""Check the Warsaw films, lines and stage texts against the layout. Exit code 1 and a list when something is wrong.

    python -X utf8 -B check_cinema.py

Heights come from Saved/Warsaw/cinema/surface.json when check_on_map.py has written it, else from the assumed ones in camera.py.
check_on_map.py measures the saved map with the poses this writes to Saved/Warsaw/cinema/poses.json.
"""
import json
import math
import re
import sys

import build_cinema as build
import camera as cam
import speech

STEP = 0.1
CLEAR = 300                     # cm between the camera and a roof
LOWEST = 1500                   # cm between the camera and the ground
LETTERBOX = 0.8                 # part of the picture height between the bars
LAND = 47250                    # half size of the landscape, 15 x 63 m components
LENGTHS = {"Opening": (40, 60)}
OTHER = (5, 12)
Z_SHARE = (0.18, 0.32)
TH = {"the", "this", "that", "then", "than", "they", "them", "these", "those", "their", "there"}
Z = {"ze", "zis", "zat", "zen", "zan", "zey", "zem", "zese", "zose", "zeir", "zere"}
PLAIN = {"ze": "the", "zis": "this", "zat": "that", "zey": "they", "zem": "them", "zeir": "their", "zere": "there", "zen": "then", "und": "and"}
PORTRAITS = {"GermanAnnouncer", "SovietInterceptStarik"}
WANTED = PORTRAITS | {"PolishLeader", "PolishFighter", "DirectorOfHarvest"}
TAGS = {"WAR_Silo_1", "WAR_Silo_2", "WAR_Silo_3", "WAR_Silo_4", "WAR_MainGate", "WAR_SecondWay", "WAR_Pocket_Brewery", "WAR_Pocket_Power",
        "WAR_Pocket_OldTown", "WAR_Weigh", "WAR_Dump", "WAR_Junction", "WAR_PalmHouse"}         # WarsawBuild.md, section 5
NEW_TAGS = {"WAR_HQ", "WAR_Vault", "WAR_GrainTruck", "WAR_Boats", "WAR_ConvoySouth", "WAR_ConvoyRiver"}   # asked of the mission
BANNED = r"ghetto|muran|umschlag|\bwola\b|pavilion|pawilon|sturmtiger|phytophage|demeter|svarog|firebreak"
REPEATED = ("Convoy_South Convoy_River Hungry_Brewery Hungry_Power Hungry_OldTown Attack_Brewery Attack_Power Attack_OldTown "
            "Delivered_Brewery Delivered_Power Delivered_OldTown DugIn_Brewery DugIn_Power DugIn_OldTown Crossing_Raided Praga_Probe "
            "Division_Called Battery Weigh_NextSouth Weigh_NextRiver Silo_1 Silo_2 Silo_3").split()
STAGES = ("Praga GrainTruck DryVistula HungryPockets Citadel KeepHQ WeighStation AmmoDump RailJunction PalmHouse BerlingsBoats").split()
problems, notes = [], []


def require(ok, message):
    if not ok:
        problems.append(message)


def hides(eye, focus, walls, skip):
    for i in range(1, 58):
        p = [cam.lerp(eye[k], focus[k], i / 60) for k in range(3)]
        for name, shape, low, high in walls:
            if name not in skip and low <= p[2] <= high and cam.inside(p, shape):
                return name
    return None


class Surface:
    """What lies on top every 2 m of the saved map."""
    NEAR = 1500                 # cm around the focus that belong to the subject

    def __init__(self, path):
        data = json.loads(path.read_text(encoding="utf-8"))
        self.step, self.half, self.heights = data["step"], data["half"], data["heights"]
        self.names, self.owners, self.columns = data["names"], data["owners"], 2 * data["half"][1] // data["step"] + 1

    def at(self, x, y):
        i, j = round((x + self.half[0]) / self.step), round((y + self.half[1]) / self.step)
        inside = abs(x) <= self.half[0] and abs(y) <= self.half[1]
        return (self.heights[i * self.columns + j], self.names[self.owners[i * self.columns + j]]) if inside else (-9999, "")

    def hides(self, eye, focus):
        far = math.dist(eye, focus)
        for i in range(1, int((far - self.NEAR) // 100)):
            p = [cam.lerp(eye[k], focus[k], i * 100 / far) for k in range(3)]
            high, name = self.at(p[0], p[1])
            if p[2] < high:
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
            point = cam.ground(state, sx, sy, cam.LOW)
            if point is None or max(abs(point[0]), abs(point[1])) > LAND:
                problems.append(f"{label}: sees past the landscape")
                return 0, 0
            seen += 1
            if abs(point[0]) > half[0] or abs(point[1]) > half[1]:
                outside += 1
            elif not any((point[0] - x) ** 2 + (point[1] - y) ** 2 <= r * r for x, y, r in circles):
                dark += 1
    return dark / seen, outside / seen


def check_shot(label, shot):
    for key in ("PitchStart", "PitchEnd"):
        require(-40 <= shot[key] <= 30, f"{label}: {key} is outside -40..30")
    require(0 <= shot["BlendInSeconds"] <= shot["Seconds"] and shot["Seconds"] >= 0.5, f"{label}: times")
    require(0 < shot["RevealRadius"] <= 20000, f"{label}: reveal radius")
    require(all(0 < shot[key] <= 20000 for key in ("ArmLengthStart", "ArmLengthEnd")), f"{label}: arm length")
    for key in ("FocusStart", "FocusEnd"):
        point = shot[key]
        near = cam.height(point["X"], point["Y"])
        require(abs(point["Z"] - near) <= 50, f"{label}: {key} hangs {point['Z'] - near:.0f} cm off the ground")


def check_films(shots, lines, half):
    walls, used, poses_out = cam.blocks(), {}, []
    measured = cam.ROOT / "Saved/Warsaw/cinema/surface.json"
    surface = Surface(measured) if measured.exists() else None
    notes.append("heights: " + ("measured on the map" if surface else "assumed"))
    by_audio = {row["audio"]: row for row in lines["filmLines"]}
    for name, film in shots["source"].items():
        tour, rows, settings = film["Shots"], shots["storyboard"][name]["rows"], film["Settings"]
        require(len(tour) == len(rows), f"{name}: storyboard rows")
        require(settings["bAllowSkipping"] and settings["bPawnFollowsFocus"], f"{name}: settings")
        circles = reveals(tour)
        worst_dark = worst_out = 0
        for index, (shot, row) in enumerate(zip(tour, rows)):
            label = f"{name} shot {index + 1}"
            check_shot(label, shot)
            if shot["VoiceLine"]:
                line = by_audio.get(shot["VoiceLine"])
                require(line is not None, f"{label}: unknown line")
                if line:
                    used.setdefault(line["name"], []).append((name, index + 1))
                    require(line["portrait"] == shot["VoiceLinePortrait"], f"{label}: portrait")
                    require(shot["VoiceLineDelaySeconds"] + line["seconds"] + build.TAIL <= shot["Seconds"] + 1e-6, f"{label}: line does not fit")
            hidden = total = 0
            for step in range(int(shot["Seconds"] / STEP) + 1):
                state = cam.pose(tour, index, step * STEP)
                eye = cam.camera(state)
                at = f"{label} at {step * STEP:.1f} s"
                require(abs(eye[0]) <= half[0] and abs(eye[1]) <= half[1], f"{at}: camera outside the play area {[round(v) for v in eye]}")
                require(abs(state[0][0]) <= half[0] and abs(state[0][1]) <= half[1], f"{at}: focus outside")
                require(eye[2] - cam.height(eye[0], eye[1]) >= LOWEST, f"{at}: camera too low")
                if surface:
                    roof = max(surface.at(eye[0] + dx, eye[1] + dy)[0] for dx in (-CLEAR, 0, CLEAR) for dy in (-CLEAR, 0, CLEAR))
                    require(eye[2] >= roof + CLEAR, f"{at}: camera inside or just above {surface.at(eye[0], eye[1])[1]}")
                for block, shape, low, high in () if surface else walls:
                    if low - CLEAR <= eye[2] <= high + CLEAR and cam.inside(eye, shape):
                        problems.append(f"{at}: camera inside {block}")
                if step * STEP >= shot["BlendInSeconds"]:
                    total += 1
                    hidden += (surface.hides(eye, state[0]) if surface else hides(eye, state[0], walls, row["subject"])) is not None
                if step % 10 == 0:
                    dark, out = check_view(at, state, circles, half)
                    worst_dark, worst_out = max(worst_dark, dark), max(worst_out, out)
                if step % 5 == 0:
                    poses_out.append({"at": at, "eye": [round(v, 1) for v in eye], "focus": [round(v, 1) for v in state[0]]})
            # "*" marks a flight over a street or a district, which has no single subject.
            # A named subject (silos, wall) may stand before the focus on the measured map.
            require(row["subject"] == ["*"] or (surface and row["subject"]) or hidden <= 0.1 * total, f"{label}: subject hidden {hidden}/{total} of the time")
        require(worst_dark <= 0.05, f"{name}: {worst_dark:.0%} of a frame lies in the fog")
        seconds = sum(shot["Seconds"] for shot in tour) + settings["ReturnSeconds"]
        low, high = LENGTHS.get(name, OTHER)
        require(low <= seconds <= high + 1e-6, f"{name} is {seconds:.1f} s, allowed {low}-{high}")
        notes.append(f"{name:16s} {seconds:5.1f} s, fogged {worst_dark:.0%}, beyond the play area up to {worst_out:.0%} of a frame")
        require(shots["properties"][name] == build.film_properties(film), f"{name}: run build_cinema.py")
    for row in lines["filmLines"]:
        places = {(film, row["shot"]) for film in row["film"]}
        require(set(used.get(row["name"], [])) == places, f"{row['name']}: the shot and the line do not name each other")
    target = cam.ROOT / "Saved/Warsaw/cinema"
    target.mkdir(parents=True, exist_ok=True)
    (target / "poses.json").write_text(json.dumps(poses_out), encoding="utf-8")


def plain(text):
    return re.sub(r"[A-Za-z]+", lambda m: PLAIN.get(m[0].lower(), m[0]).lower(), text)


def check_lines(lines):
    rows = lines["entries"] + lines["filmLines"]
    for key in ("id", "name", "spoken"):
        values = [row[key] for row in rows]
        require(len(values) == len(set(values)), f"{key} is not unique")
    require([row["id"] for row in rows] == list(range(1, len(rows) + 1)), "ids are not 1..n")
    count, groups = {"th": 0, "z": 0}, {}
    for row in rows:
        name, text, clean = row["name"], row["spoken"], speech.english(row)
        words = re.findall(r"[a-z']+", text.lower())
        require(re.fullmatch(r"Warsaw_\w+", name), f"{name}: name")
        require((row["definition"]["Portrait"] if "definition" in row else row["portrait"]) in PORTRAITS, f"{name}: portrait")
        require(row["wantedPortrait"] in WANTED, f"{name}: wanted portrait")
        require(speech.audio(row).endswith(f"/Warsaw/{name}.{name}"), f"{name}: audio path")
        require(bool(clean) and not re.search("[а-яё]", clean, re.I), f"{name}: subtitle must be English")
        require(not re.search(r"\b(ze|zis|zat|zey|und|vill|zh\w*)\b", clean.lower()), f"{name}: accent in the subtitle")
        require("zh" not in text.lower(), f"{name}: zh spelling")
        require(not re.search(BANNED, (text + clean).lower()), f"{name}: a name the contract or the lore forbids")
        require(1 <= row["seconds"] <= (15 if name == "Warsaw_Open_1944" else 9.5), f"{name}: {row['seconds']} s")
        require(row["recorded"] or row["seconds"] == speech.estimate(row), f"{name}: run build_cinema.py")
        parts = speech.sentences(row)
        times = [t for part in parts for word in part["Words"] for t in (word["StartSeconds"], word["EndSeconds"])]
        require(times == sorted(times) and times[-1] <= row["seconds"], f"{name}: word times")
        require(all(len(" ".join(w["Text"] for w in part["Words"])) <= speech.BOX for part in parts), f"{name}: too wide for the box")
        require(" ".join(w["Text"] for part in parts for w in part["Words"]) == clean, f"{name}: words lost")
        if row["speaker"] == "Advisor":
            kinds = ["z" if w in Z else "th" for w in words if w in Z | TH]
            for kind in kinds:
                count[kind] += 1
            require("zz" not in "".join("z" if k == "z" else "t" for k in kinds), f"{name}: two z words in a row")
            require(words[0] not in Z, f"{name}: starts with a z word")
        else:
            require(not set(words) & Z, f"{name}: only the advisor has the accent")
        if row["speaker"] != "Director of Harvest":
            require(plain(text) == clean.lower(), f"{name}: the subtitle says something else")
        if "definition" in row:
            groups.setdefault(row["group"], []).append(row)
            require(row["priority"] in (1, 2, 3, 4) and row["cooldownSeconds"] >= 0 and row["trigger"], f"{name}: play rules")
            require(row["oncePerMatch"] or row["cooldownSeconds"] > 0, f"{name}: repeats without a pause")
            require(row["definition"]["MapAnchor"] in TAGS | NEW_TAGS | {None}, f"{name}: map anchor")
    for name in REPEATED:
        require(2 <= len(groups.get("Warsaw_" + name, [])) <= 3, f"{name}: needs 2-3 variants")
    share = count["z"] / (count["z"] + count["th"])
    require(Z_SHARE[0] <= share <= Z_SHARE[1], f"z share {share:.0%}")
    notes.append(f"{len(rows)} lines, {sum(row['seconds'] for row in rows) / 60:.1f} minutes, z on {share:.0%} of the advisor's th-words")


def check_stages(stages):
    rows = stages["stages"]
    require([row["suffix"] for row in rows] == STAGES, "stage list")
    require([row["id"] for row in rows] == list(range(1, len(STAGES) + 1)), "stage ids")
    for row in rows:
        require(row["package"].endswith("/GerCampaign/Warsaw/Mission_Warsaw_" + row["suffix"]), f"{row['suffix']}: package")
        require(row["title"] and row["description"] and row["objective"] in ("Major", "Bonus"), f"{row['suffix']}: text")
        require(row["properties"] == build.stage_properties(row), f"{row['suffix']}: run build_cinema.py")
        for text in [row["description"], row["title"]] + [live["description"] for live in row["liveTexts"]]:
            require(text.count("{") == text.count("}") and len(re.findall(r"<Text_\w+>", text)) == text.count("</>"), f"{row['suffix']}: {text}")
            require(not re.search(BANNED, text.lower()), f"{row['suffix']}: forbidden name")


def main():
    shots, lines, stages = (build.load(name) for name in ("shots.json", "lines.json", "stages.json"))
    check_films(shots, lines, cam.DATA["bounds"]["half_size"])
    check_lines(lines)
    check_stages(stages)
    print("\n".join(notes))
    unique = list(dict.fromkeys(problems))
    print("\n".join("PROBLEM " + text for text in unique[:60]) or "Warsaw cinema data OK")
    return 1 if unique else 0


if __name__ == "__main__":
    sys.exit(main())
