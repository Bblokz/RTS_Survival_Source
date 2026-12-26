"""Reads the JSON files of this folder and works out everything that needs no Unreal: positions, food at a checkpoint, names.

check_content.py tests what this module returns; import_layout.py and build_data.py write the same values into assets.
"""
import json
import math
import os
import re

ROOT = "D:/UE5Projects/RTS_Survival"
HERE = os.path.dirname(os.path.abspath(__file__)).replace("\\", "/")
CODE = ROOT + "/Source/RTS_Survival"
CINEMA = ROOT + "/Source/Tools/WarsawMap/cinema"
LAYOUT = ROOT + "/MapDesigner/Warsaw/warsaw_C.layout.json"
DATA = "/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/"
STAGES = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Warsaw/"
POCKETS = ("Brewery", "Power", "OldTown")
# Points the C++ asks for by name, and what tests and checkpoints use.
NEEDED = ["hq", "vault", "vision", "battery", "truck", "weigh", "dump", "junction", "palmhouse", "boats", "slip_n", "slip_m", "slip_s",
          "dz_breach", "dz_breach_2", "dz_assault", "pocket_brewery", "pocket_power", "pocket_oldtown", "sp_convoy", "sp_convoy_b",
          "sp_gate", "sp_river", "sp_south", "sp_east"]
NEEDED_PATHS = ["convoy", "convoy_b", "raid_1", "raid_2", "raid_3", "raid_4", "raid_5", "raid_6"]
# The code calls the second circle at the vault "vision".
ALIASES = {"vision": "vault_vision"}


def read(name):
    path = name if "/" in name else HERE + "/" + name
    with open(path, encoding="utf-8-sig") as handle:
        return json.load(handle)


# ----- positions -----

def positions():
    """(points, yaws, paths) of the layout in cm. North is +X and east is +Y, so a bearing is the yaw as it stands."""
    layout, tuning = read(LAYOUT), read("tuning.json")
    points, yaws = {}, {}
    for feature in layout["features"]:
        spot = (feature.get("circle") or {}).get("at") or feature.get("at")
        if feature["kind"] == "ramp":
            # A slipway runs from the river bed up; the landing is its upper end.
            spot = feature["path"][-1]
        if spot is None:
            continue
        points[feature["id"]] = [float(spot[0]), float(spot[1])]
        facing = feature.get("bearing", feature.get("yaw"))
        if facing is not None:
            yaws[feature["id"]] = turned(float(facing))
    paths = {path["id"]: [[float(x), float(y)] for x, y in path["points"]] for path in layout["paths"]}
    for alias, name in ALIASES.items():
        if name in points:
            points[alias] = points[name]
    for name, end in tuning["path_ends"].items():
        paths[name][-1] = [float(end[0]), float(end[1])]
    for name, (path, index) in tuning["spots"].items():
        points[name] = paths[path][index]
    for name, (path, first, second) in tuning["yaws"].items():
        yaws.setdefault(name, bearing(paths[path][first], paths[path][second]))
    return points, yaws, paths


def turned(degrees):
    return (degrees + 180.0) % 360.0 - 180.0


def bearing(start, end):
    return math.degrees(math.atan2(end[1] - start[1], end[0] - start[0]))


def length(path):
    return sum(math.dist(a, b) for a, b in zip(path, path[1:]))


def raid_rows(paths):
    return [{"target": row["target"], "weight": row["weight"], "path": row["path"], "place": paths[row["path"]][-1]}
            for row in read("tuning.json")["raids"]]


# ----- fixed posts -----

# The team of the defences writes this file; take_posts.py copies it next to this script, so a build never depends on Saved.
# WARSAW_POSTS names another file of that folder, for example posts_second.json for the second map save.
POSTS_SOURCE = ROOT + "/Saved/Warsaw/defences/" + os.environ.get("WARSAW_POSTS", "posts.json")
FITS = {"gun": "Gun", "vehicle": "Vehicle", "squad": "Squad"}
# The gate garrison in the courtyard, and the raids that block the road of a pocket.
EXTRA_POST_LISTS = ("g_gate_court", "raid_3", "raid_4", "raid_5")


def posts():
    """{list name: [{at (cm), yaw, fits, sector}]}; empty until the file was taken over."""
    return read("posts.json")["posts"] if os.path.exists(HERE + "/posts.json") else {}


def fit_of(unit):
    """The same as WarsawEnemyRules::GetFit."""
    if not unit.startswith("Squad_"):
        return "vehicle"
    return "gun" if unit in ("Squad_Rus_Maxim", "Squad_Rus_53K_45MM", "Squad_Rus_Zis_76MM") else "squad"


def scaled(names, factor):
    """The same as WarsawEnemyRules::ScaleUnits."""
    out, base, done = [], 0, 0
    for kind in dict.fromkeys(names):
        base += names.count(kind)
        count = max(1, math.floor(base * factor + 0.5) - done)
        done += count
        out += [kind] * count
    return out


def take_posts(rows, names):
    """The same as WarsawEnemyRules::TakePosts: per unit its post, None = the ring."""
    left, out = list(rows), []
    for name in names:
        row = next((r for r in left if r["fits"] == fit_of(name)), None)
        if row is not None:
            left.remove(row)
        out.append(row)
    return out


# ----- clock -----

def numbers():
    """The defaults of FWarsawNumbers and FWarsawWorldNumbers as they stand in the headers, so nothing is written twice."""
    out = {}
    for path, struct in ((CODE + "/Missions/Warsaw/Rules/WarsawTypes.h", "FWarsawNumbers"),
                         (CODE + "/Missions/Warsaw/Data/WarsawData.h", "FWarsawWorldNumbers")):
        body = re.search(r"struct RTS_SURVIVAL_API %s\b.*?\n\};" % struct, open(path, encoding="utf-8-sig").read(), re.S).group(0)
        for name, value in re.findall(r"^\s*(?:float|int32) (\w+) = ([-\d.]+)f?;", body, re.M):
            out[name] = float(value)
    return out


def play_food(history, seconds, blocked=(), n=None):
    """Lets the food fall for this long and gives the trucks of the history. Same steps as FWarsawRules::Step_Food."""
    n = n or numbers()
    pockets = {p: {"Food": n["FoodAtStart"], "Trucks": 0, "Life": "Hungry", "bIsBlocked": p in blocked} for p in POCKETS}
    dug, due = 0.0, sorted(history)
    for second in range(int(max(0, seconds)) + 1):
        while due and due[0][0] <= second:
            pocket = pockets[due.pop(0)[1]]
            if pocket["Life"] == "Fallen":
                continue
            brewery_helps = pockets["Brewery"]["Life"] == "Joined"
            pocket["Food"] = min(1.0, pocket["Food"] + n["FoodPerTruckWithBrewery" if brewery_helps else "FoodPerTruck"])
            pocket["Trucks"] += 1
            if pocket["Trucks"] >= n["TrucksToJoin"]:
                pocket["Life"] = "Joined"
        if second >= int(seconds):
            break
        for pocket in pockets.values():
            if pocket["Life"] == "Fallen":
                continue
            pocket["Food"] = max(0.0, pocket["Food"] - 1.0 / n["FullFoodSeconds"])
            if pocket["Food"] <= 0.0:
                pocket["Life"], pocket["bIsBlocked"] = "Fallen", False
        dug += 1.0 if pockets["OldTown"]["Life"] == "Joined" else 0.0
    return pockets, dug


def checkpoints():
    """The rows of checkpoints.json with everything filled in that play would have made of them."""
    data, n = read("checkpoints.json"), numbers()
    rows = []
    for row in data["checkpoints"]:
        clock, landing = float(row["clock"]), float(data["landing"])
        held = landing if clock >= landing else -1.0
        burned = float(row.get("burned", -1.0))
        hunger = clock - landing if held >= 0.0 else -1.0
        # The food stops falling at the breach.
        fed = hunger - max(0.0, burned)
        history = data["histories"][row["history"]] if "history" in row else []
        pockets, dug = play_food(history, fed, row.get("blocked", ()), n)
        friends = sum(p["Life"] == "Joined" for p in pockets.values())
        rows.append({
            "name": row["name"], "look_at": row["look_at"], "stage": row["stage"], "clock": clock, "held": held, "hunger": hunger,
            "hq": row.get("hq", True), "grain_truck": row.get("grain_truck", True), "pockets": pockets, "dug": dug,
            "sites": row.get("sites", []), "dead": row.get("dead", []), "breached": burned >= 0.0, "second_way": row.get("second_way", False),
            "burned": max(0.0, burned), "vault": n["VaultSeconds"] + n["VaultSecondsPerPocket"] * friends,
            "force": units(data["forces"][row["force"]]) if "force" in row else [], "point": row["point"],
            "waiting_trucks": row.get("waiting_trucks", 0)})
    return rows


# ----- names -----

def repeat(entries):
    """["A*2", "B"] -> ["A", "A", "B"]"""
    out = []
    for entry in entries:
        name, _, count = entry.partition("*")
        out += [name] * int(count or 1)
    return out


units = repeat


def enum_names(header, enum):
    """Entries of a C++ enum in order; none of the enums used here sets a value by hand."""
    text = open(CODE + "/" + header, encoding="utf-8-sig", errors="replace").read()
    body = re.search(r"enum class %s\b[^{]*\{(.*?)\n\s*\};" % enum, text, re.S).group(1)
    body = re.sub(r"/\*.*?\*/|//[^\n]*", "", body, flags=re.S)
    body = re.sub(r"UMETA\s*\((?:[^()]|\([^()]*\))*\)", "", body)
    return [entry.split("=")[0].strip() for entry in body.split(",") if entry.strip()]


def quoted(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def unit_t3d(name):
    """One FEnemyPlacementUnit as import text."""
    if name.startswith("Squad_"):
        return "(Kind=Squad,SquadSubtype=%s)" % name
    return "(Kind=Vehicle,VehicleSubtype=%s)" % name


def units_t3d(names):
    return "(" + ",".join(unit_t3d(n) for n in names) + ")"


# ----- stages, films and messages (texts of the cinema folder) -----

def localized(space, key, text):
    return "NSLOCTEXT(%s, %s, %s)" % (quoted(space), quoted(key), quoted(text))


def _filled(value, live, n):
    """Puts the texts of the cinema folder and the numbers of the clock into the steps of a graph."""
    if isinstance(value, list):
        return [_filled(entry, live, n) for entry in value]
    if isinstance(value, str) and value.startswith("$"):
        return int(n[value[1:]])
    if not isinstance(value, dict):
        return value
    if "live" in value:
        return {"call": "SetPlate", "args": dict(zip(("Title", "Description"), live[value["live"]]))}
    return {key: _filled(entry, live, n) for key, entry in value.items()}


def stages():
    """The rows of stages.json with their texts: asset, title, description, objective type, centre and the finished graph."""
    words = {row["suffix"]: row for row in read(CINEMA + "/stages.json")["stages"]}
    n, points, out = numbers(), positions()[0], []
    for row in read("stages.json")["stages"]:
        # A text in our own file goes before the first draft of the cinema team.
        text = dict(words[row["suffix"]], **row.get("words", {}))
        live = {t["when"]: (t["title"] or text["title"], t["description"]) for t in text["liveTexts"]}
        asset = text["package"]
        state = "(MissionTitle=%s,MissionDescription=%s,ObjectiveType=%s)" % (
            localized("WarsawStages", row["suffix"] + "_Title", text["title"]),
            localized("WarsawStages", row["suffix"] + "_Text", text["description"]), text["objective"])
        trigger = row["trigger"].split()
        out.append({
            "suffix": row["suffix"], "asset": asset, "class": row["class"], "MissionWidgetState": state, "title": text["title"],
            "trigger": trigger[0], "after": trigger[1] if len(trigger) > 1 else None,
            "centre": points[row["point"]] if "point" in row else None, "radius": row.get("radius"),
            "graph": {"variables": row.get("variables", []), "events": _filled(row["events"], live, n)}})
    return out


VARIANT_RULES = {"": "InTurn", "in turn": "InTurn", "one at random": "Random",
                 "A for the first truck, B for the second, C from the third on": "ByDeliveries"}


def cues(has_asset=lambda package: True):
    """{group: import text of FWarsawCue}. has_asset says whether a recording exists; without one the text stands alone."""
    data = read(CINEMA + "/lines.json")
    groups = {}
    for entry in data["entries"]:
        group = groups.setdefault(entry["group"], {"lines": [], "rule": entry["variantRule"], "priority": entry["priority"],
                                                   "repeat": entry["cooldownSeconds"], "once": entry["oncePerMatch"]})
        words = entry["definition"]
        group["lines"].append((entry["name"], words["Subtitle"], words["Portrait"], words["Audio"], entry["seconds"]))
    for entry in read("extra_lines.json")["entries"]:
        groups.setdefault(entry["group"], {"lines": [], "rule": "", "priority": entry["priority"], "repeat": 0, "once": True})["lines"].append(
            (entry["group"], entry["text"], entry["portrait"], None, entry["seconds"]))
    # The lines of the films, for when a film cannot run and the line goes by radio.
    for line in data["filmLines"]:
        groups.setdefault(line["name"], {"lines": [], "rule": "", "priority": 2, "repeat": 0, "once": True})["lines"].append(
            (line["name"], line["subtitle"], line["portrait"], line["audio"], line["seconds"]))
    out = {}
    for name, group in groups.items():
        lines = []
        for key, text, portrait, audio, seconds in group["lines"]:
            voice = quoted(audio) if audio and has_asset(audio.rsplit(".", 1)[0]) else "None"
            lines.append("(Text=%s,Voice=%s,Portrait=%s,Seconds=%s)" % (localized("WarsawCues", key, text), voice, portrait, seconds))
        out[name] = "(Variants=(%s),VariantRule=%s,Priority=%d,RepeatSeconds=%s,bOncePerMatch=%s)" % (
            ",".join(lines), VARIANT_RULES[group["rule"]], group["priority"], group["repeat"], bool(group["once"]))
    return out


# Films that are never interrupted have no line for the radio.
RADIO = {"SecondWay": "Warsaw_SecondWay_Open", "LandingNorth": "Warsaw_Land_Crossed", "LandingMiddle": "Warsaw_Land_Crossed",
         "LandingSouth": "Warsaw_Land_Crossed"}


def films(has_asset=lambda package: True):
    """{film: import text of FWarsawFilm}. A voice line that is not recorded is left out: the shot then runs without it."""
    out = {}
    for name, parts in read(CINEMA + "/shots.json")["properties"].items():
        radio = RADIO.get(name) or (re.sub(r"^(Joined|Fallen)", r"Warsaw_\1_", name) if name[:6] in ("Joined", "Fallen") else "None")
        shots = re.sub(r'VoiceLine="([^"]+)",?', lambda m: m.group(0) if has_asset(m.group(1).rsplit(".", 1)[0]) else "", parts["Shots"])
        out[name] = "(Shots=%s,Settings=%s,RadioCue=%s)" % (shots, parts["Settings"], radio)
    return out


def map_t3d(rows):
    return "(" + ",".join("(%s, %s)" % (quoted(key), value) for key, value in rows.items()) + ")"
