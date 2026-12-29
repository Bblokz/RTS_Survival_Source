"""Reads the JSON files of this folder and works out everything that needs no Unreal: positions, posts, texts, names.

check_content.py tests what this module returns; import_layout.py and build_data.py write the same values into assets.
"""
import json
import math
import os
import re

ROOT = "D:/UE5Projects/RTS_Survival"
HERE = os.path.dirname(os.path.abspath(__file__)).replace("\\", "/")
CODE = ROOT + "/Source/RTS_Survival"
# While the code is being put together it lies outside the project, see mission/tools/trial.py.
MISSION_CODE = CODE + "/Missions/Velbert/"
if not os.path.exists(MISSION_CODE + "Rules/VelbertTypes.h"):
    MISSION_CODE = "V:/RR_Velbert/mission/draft/Velbert/"
CINEMA = ROOT + "/Source/Tools/VelbertMap/cinema"
LAYOUT = ROOT + "/MapDesigner/MissionIdeas/decoy/decoy_C.layout.json"
WORK = "V:/RR_Velbert/mission"
WORKSHOP = "V:/RR_Velbert/workshop/placement.json"
DATA = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/"
STAGES = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Velbert/"
HALF = (30000.0, 37500.0)

# The order of EVelbertPlace.
PLACES = ("workshop", "lie_1", "lie_2", "lie_3", "basket_1", "basket_2", "basket_3")
GUN_PLACES = ("guns_1", "guns_2", "guns_3")
LIES = 3
DUMMIES = 4
# Points that are features of the layout, by the names the code asks for.
FEATURES = {"hq": "hq", "g_control": "garrison", "g_guns": "garrison_2", "g_south": "garrison_3", "g_north": "garrison_4", "g_post": "garrison_5",
            "ammo_ambush": "ambush", "forward_base": "fob", "spawn": "spawn", "exit": "exit"}
# Points that another team fixed after the layout: guns (V:/RR_Velbert/guns/for_others.md), death (mission_request.md), decoy (contract, section 7).
FIXED = {"control": (-7800, -5600), "post": (-20600, 29200), "graveyard": (-25000, 34600), "workshop": (-4400, -30000), "opening_lamp": (400, -21600),
         "guns_1": (23800, -21800), "guns_2": (26600, 2500), "guns_3": (27900, 26600),
         "basket_1": (22400, -12400), "basket_2": (22400, 8200), "basket_3": (24600, 30800)}
WORKS = {"lie_1": "works", "lie_2": "works_2", "lie_3": "works_3"}
BRIDGES = {"broken_bridge": "hb2", "north_bridge_2": "nb2"}

# The roads of the mission in metres (east, north), as measured on the layout; each begins or ends where the code wants it.
ROADS_M = {
    "ammo": [(-374, 262), (-300, 260), (-236, 250)],
    # The layout draws these two straight across the stream; the howitzers take the two north bridges, as the column does.
    # The gun places are open to the north only: they drive round the east end of the banks to the lanes, not through the place.
    "guns_move_1": [(-176, 254), (-109, 232), (-44, 222), (22, 212), (64, 268)],
    "guns_move_2": [(64, 268), (98, 246), (104, 205), (196, 222), (252, 238), (305, 262)],
    # The first point is at the edge of the map: an attack comes and goes there. Attacks 2 and 3 start east of the gun place, so that
    # their tanks do not meet the howitzers that are driving into it.
    "attack_1": [(-150, 298), (-128, 240), (-110, 160), (-104, 74), (-104, 44)],
    "attack_2": [(92, 298), (98, 250), (106, 208), (120, 160), (120, 98)],
    "attack_3": [(318, 298), (322, 255), (322, 180), (318, 150)],
    # Second ways in, for a player who stands near the first one. They go round the gun places on the west side.
    "attack_1_b": [(-60, 298), (-74, 236), (-109, 233), (-112, 160), (-104, 74), (-104, 44)],
    "attack_2_b": [(-60, 298), (-74, 236), (-44, 222), (22, 212), (106, 208), (120, 160), (120, 98)],
    "attack_3_b": [(186, 298), (196, 222), (252, 238), (296, 250), (322, 250), (322, 180), (318, 150)],
    "column": [(-138, 298), (-124, 250), (-60, 228), (-44, 222), (22, 212), (105, 206), (196, 222), (252, 238), (300, 256), (325, 254),
               (323, 180), (334, 166), (323, 180), (323, 255), (374, 244)],
    # Measured on the real map (29 December): the group on the short road reached the works after 160 s. It goes for the headquarters, so that a broken lie
    # without any army is lost after 200 to 260 s. The group for the yard takes the long way round and comes about two minutes later.
    # division_1 ends in the lane of the yard, which the workshop agent keeps free, by the level crossing at y -29630.
    "division_1": [(-150, 298), (-139, 250), (-109, 232), (-44, 222), (22, 212), (120, 208), (122, 126), (109, 39), (108, -26), (108, -108),
                   (24, -142), (-34, -150), (-100, -151), (-150, -157), (-212, -157), (-257, -131), (-290, -110), (-296, -75)],
    "division_2": [(-150, 298), (-128, 240), (-110, 160), (-104, 74), (-115, 24), (-114, -50), (-124, -84), (-138, -156), (-160, -158),
                   (-212, -157), (-257, -150), (-296, -190)],
    # A repaired tank: from behind the goods shed over the second level crossing into the tank lane, over the first one out to the high road.
    "repair_out": [(-276, -89.5), (-254, -89.5), (-254, -74.75), (-296.3, -74.75), (-296.3, -115), (-300, -142)],
    # A polygon: buildings in here stop working during a blackout.
    "dark_zone": [(-374, -274), (-232, -274), (-232, 26), (-374, 26)],
}
FLIGHTS = ("flight", "flight_2", "flight_3", "flight_4")
NEEDED = ["hq", "control", "post", "graveyard", "broken_bridge", "north_bridge_2", "opening_lamp", *PLACES, *GUN_PLACES]
NEEDED_PATHS = list(ROADS_M)


TERRAIN = "V:/RR_Velbert/terrain/gen/Ger_Velbert_layout.json"


def read(name):
    path = name if "/" in name else HERE + "/" + name
    with open(path, encoding="utf-8-sig") as handle:
        return json.load(handle)


# ----- positions -----

def middle(polygon):
    """Centre of area."""
    area = x = y = 0.0
    for (x0, y0), (x1, y1) in zip(polygon, polygon[1:] + polygon[:1]):
        cross = x0 * y1 - x1 * y0
        area, x, y = area + cross, x + (x0 + x1) * cross, y + (y0 + y1) * cross
    return [x / (3.0 * area), y / (3.0 * area)]


def positions():
    """(points, yaws, paths) in cm. North is +X and east is +Y, so a bearing is the yaw as it stands."""
    layout = read(LAYOUT)
    features = {row["id"]: row for row in layout["features"]}
    regions = {row["id"]: row for row in layout["regions"]}
    points = {name: [float(v) for v in features[source]["at"]] for name, source in FEATURES.items()}
    points.update({name: [float(x), float(y)] for name, (x, y) in FIXED.items()})
    points.update({name: middle(regions[source]["polygon"]) for name, source in WORKS.items()})
    points.update({name: [sum(axis) / 2.0 for axis in zip(*features[source]["ends"])] for name, source in BRIDGES.items()})
    points.update({name: [float(x), float(y)] for name, (x, y) in read("tuning.json")["spots"].items()})
    paths = {name: [[north * 100.0, east * 100.0] for east, north in road] for name, road in ROADS_M.items()}
    # Facings: every gun place looks where its middle howitzer looks, the forces of a checkpoint look north.
    yaws = {name: posts()[name][1]["yaw"] for name in GUN_PLACES}
    yaws["hq"] = 0.0
    return points, yaws, paths


def ring_radii():
    """The ring of a lie lies just outside the round track of its train."""
    tracks = {row["id"]: row["points"] for row in read(LAYOUT)["paths"]}
    points = positions()[0]
    return [max(math.dist(points[lie], at) for at in tracks[track]) + 500.0
            for lie, track in zip(WORKS, ("ring_track", "ring_track_2", "ring_track_3"))]


def flight_lines():
    paths = {row["id"]: row["points"] for row in read(LAYOUT)["paths"]}
    return [[[float(x), float(y)] for x, y in paths[name]] for name in FLIGHTS] + [read("tuning.json")["extra_line"]]


def turned(degrees):
    return (degrees + 180.0) % 360.0 - 180.0


def length(path):
    return sum(math.dist(a, b) for a, b in zip(path, path[1:]))


def distance_to_road(point, road):
    best = float("inf")
    for a, b in zip(road, road[1:]):
        dx, dy = b[0] - a[0], b[1] - a[1]
        share = max(0.0, min(1.0, ((point[0] - a[0]) * dx + (point[1] - a[1]) * dy) / max(1.0, dx * dx + dy * dy)))
        best = min(best, math.dist(point, (a[0] + share * dx, a[1] + share * dy)))
    return best


def is_inside(point, polygon):
    inside = False
    for (x0, y0), (x1, y1) in zip(polygon, polygon[1:] + polygon[:1]):
        if (y0 > point[1]) != (y1 > point[1]) and point[0] < (x1 - x0) * (point[1] - y0) / (y1 - y0) + x0:
            inside = not inside
    return inside


# ----- fixed posts -----

FITS = {"gun": "Gun", "vehicle": "Vehicle", "squad": "Squad"}


def height(x, y):
    """Height of the real ground in cm, or None while the terrain agent has delivered none."""
    if not os.path.exists(TERRAIN):
        return None
    with open(TERRAIN) as handle:
        layout = json.load(handle)
    land = layout["landscape"]
    column, row = (round((v - corner) / land["quad_cm"]) for v, corner in zip((x, y), land["corner"]))
    with open(layout["files"]["height"], "rb") as handle:
        handle.seek(2 * (row * land["verts_x"] + column))
        return (int.from_bytes(handle.read(2), "little") - 32768) * 100.0 / 128.0


def posts():
    """{list name: [{at (cm), yaw, fits, position}]}"""
    return read("posts.json")["posts"]


def pads():
    """Where the single howitzers stand: the first three posts of every gun place."""
    return [[float(v) for v in row["at"]] for name in GUN_PLACES for row in posts()[name][:3]]


def mills():
    """The three mills as the workshop agent delivered them."""
    rows = {tag: row["at"][:2] for row in read(WORKSHOP)["actors"] for tag in row.get("tags", []) if tag.startswith("VEL_Mill_")}
    return [[float(v) for v in rows["VEL_Mill_%d" % n]] for n in (1, 2, 3)]


def fit_of(unit):
    """The same as VelbertEnemyRules::GetFit."""
    if not unit.startswith("Squad_"):
        return "vehicle"
    return "gun" if unit in ("Squad_Rus_Maxim", "Squad_Rus_53K_45MM", "Squad_Rus_Zis_76MM") else "squad"


# ----- numbers of the C++ -----

def numbers():
    """The defaults of the clock structs as they stand in the header, so nothing is written twice."""
    text, out = open(MISSION_CODE + "Rules/VelbertTypes.h", encoding="utf-8-sig").read(), {}
    for body in re.findall(r"struct RTS_SURVIVAL_API FVelbert\w+Numbers\b.*?\n\};", text, re.S):
        for name, value in re.findall(r"^\s*(?:float|int32) (\w+) = ([-\d.]+)f?;", body, re.M):
            out[name] = float(value)
    return out


def numbers_of(header, name):
    """One default of a struct outside the clock."""
    text = open(MISSION_CODE + header, encoding="utf-8-sig").read()
    return float(re.search(r"\b%s = ([-\d.]+)f;" % name, text).group(1))


# ----- checkpoints -----

STAGE_ORDER = ("DarkStart", "Lie1", "Lie2", "Lie3", "GoHome", "HoldWorkshop")


def checkpoints():
    """The rows of checkpoints.json with everything filled in."""
    data, rows = read("checkpoints.json"), []
    repair = data["repair"]
    for row in data["checkpoints"]:
        stage = STAGE_ORDER.index(row["stage"])
        sites = (["ControlBunker"] if stage > 0 else []) + row.get("sites", [])
        # As much repaired as with the blackout only around the planes.
        done, points = divmod(float(row["clock"]) * repair["per_second"], repair["per_tank"])
        rows.append({
            "tanks": min(int(done), repair["most"]), "repair": points if done < repair["most"] else 0.0,
            "name": row["name"], "look_at": row["look_at"], "stage": row["stage"], "clock": float(row["clock"]),
            "stage_clock": float(row.get("stage_clock", 0.0)), "flight_in": float(row.get("flight_in", -1.0)), "hq": row.get("hq", True),
            "dark": row.get("dark", False), "sites": sites, "bridge": row.get("bridge", False), "lit": row.get("lit", False),
            "dummies": row.get("dummies", ["Standing", "EmptyPlot", "EmptyPlot", "Standing"]), "conviction": float(row.get("conviction", 0.0)),
            "wrecks": float(row.get("wrecks", 0.0)), "attacks": row.get("attacks", 0), "guns_moving": row.get("guns_moving", False),
            "lost_mills": row.get("lost_mills", []), "lies_fallen": row.get("lies_fallen", stage - 1 if 0 < stage < 5 else 3 if stage else 0),
            "guns_destroyed": row.get("guns_destroyed", False), "column_in": float(row.get("column_in", 60.0)), "clues": row.get("clues", 0),
            "hold_left": float(row.get("hold_left", 360.0)), "dead": row.get("dead", []),
            "force": units(data["forces"][row["force"]]) if "force" in row else [], "point": row["point"]})
    return rows


# ----- names -----

def units(entries):
    """["A*2", "B"] -> ["A", "A", "B"]"""
    out = []
    for entry in entries:
        name, _, count = entry.partition("*")
        out += [name] * int(count or 1)
    return out


def enum_names(header, enum):
    """Entries of a C++ enum in order; none of the enums used here sets a value by hand."""
    path = MISSION_CODE + header[len("Missions/Velbert/"):] if header.startswith("Missions/Velbert/") else CODE + "/" + header
    text = open(path, encoding="utf-8-sig", errors="replace").read()
    body = re.search(r"enum class %s\b[^{]*\{(.*?)\n\s*\};" % enum, text, re.S).group(1)
    body = re.sub(r'"[^"\n]*"', '""', body)
    body = re.sub(r"/\*.*?\*/|//[^\n]*", "", body, flags=re.S)
    body = re.sub(r"UMETA\s*\((?:[^()]|\([^()]*\))*\)", "", body)
    return [entry.split("=")[0].strip() for entry in body.split(",") if entry.strip()]


def quoted(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def spot(point):
    return "(X=%.3f,Y=%.3f)" % (point[0], point[1])


def spots(points):
    return "(" + ",".join(spot(p) for p in points) + ")"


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


def _filled(value, live):
    """Puts the texts into the steps of a graph."""
    if isinstance(value, list):
        return [_filled(entry, live) for entry in value]
    if not isinstance(value, dict):
        return value
    if "live" in value:
        return {"call": "SetPlate", "args": dict(zip(("Title", "Description"), live[value["live"]]))}
    return {key: _filled(entry, live) for key, entry in value.items()}


def stages():
    """The rows of stages.json with their texts: asset, title, description, objective type, centre and the finished graph."""
    words = {row["suffix"]: row for row in read(CINEMA + "/stages.json")["stages"]}
    points, out = positions()[0], []
    for row in read("stages.json")["stages"]:
        # A text in our own file goes before the draft of the cinema team.
        text = dict(words[row["suffix"]], **row.get("words", {}))
        live = {t["when"]: (t["title"] if t["title"] not in ("", None, "None") else text["title"], t["description"]) for t in text["liveTexts"]}
        state = "(MissionTitle=%s,MissionDescription=%s,ObjectiveType=%s)" % (
            localized("VelbertStages", row["suffix"] + "_Title", text["title"]),
            localized("VelbertStages", row["suffix"] + "_Text", text["description"]), text["objective"])
        trigger = row["trigger"].split()
        out.append({
            "suffix": row["suffix"], "asset": STAGES + "Mission_Velbert_" + row["suffix"], "class": row["class"], "MissionWidgetState": state,
            "title": text["title"], "description": text["description"], "live": live, "trigger": trigger[0],
            "after": trigger[1] if len(trigger) > 1 else None, "centre": points[row["point"]] if "point" in row else None, "radius": row.get("radius"),
            "graph": {"variables": row.get("variables", []), "events": _filled(row["events"], live)}})
    return out


VARIANT_RULES = {"": "InTurn", "in turn": "InTurn", "one at random": "Random", "A at lie 1, B at lie 2, C at lie 3": "ByNumber",
                 "A for the first mill, B for the second": "ByNumber", "A for the second canister, B for the third": "ByNumber",
                 "A for the first tank, B for a Panther, C and D for the others": "ByNumber"}


def cues(has_asset=lambda package: True):
    """{group: import text of FVelbertCue}. has_asset says whether a recording exists; without one the text stands alone."""
    data, groups = read(CINEMA + "/lines.json"), {}
    for entry in data["entries"]:
        group = groups.setdefault(entry["group"], {"lines": [], "rule": entry["variantRule"], "priority": entry["priority"],
                                                   "repeat": entry["cooldownSeconds"], "once": entry["oncePerMatch"]})
        words = entry["definition"]
        group["lines"].append((entry["name"], words["Subtitle"], words["Portrait"], words["Audio"], entry["seconds"]))
    for entry in read("extra_lines.json")["entries"]:
        groups.setdefault(entry["group"], {"lines": [], "rule": "", "priority": entry["priority"], "repeat": entry["repeat"], "once": False})["lines"].append(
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
            lines.append("(Text=%s,Voice=%s,Portrait=%s,Seconds=%s)" % (localized("VelbertCues", key, text), voice, portrait, seconds))
        out[name] = "(Variants=(%s),VariantRule=%s,Priority=%d,RepeatSeconds=%s,bOncePerMatch=%s)" % (
            ",".join(lines), VARIANT_RULES[group["rule"]], group["priority"], group["repeat"], bool(group["once"]))
    return out


# Films that are never dropped have no line for the radio.
RADIO = {"LieFalls1": "Velbert_Fall_1", "LieFalls2": "Velbert_Fall_2", "LieFalls3": "Velbert_Fall_3", "GunsMove": "Velbert_Guns_1",
         "ColumnArrives": "Velbert_Column_Hold", "DeathLoose1": "Velbert_Death_First", "DeathLoose2": "Velbert_Death_First",
         "DeathLoose3": "Velbert_Death_First"}


def films(has_asset=lambda package: True):
    """{film: import text of FVelbertFilm}. A voice line that is not recorded is left out: the shot then runs without it."""
    out = {}
    for name, parts in read(CINEMA + "/shots.json")["properties"].items():
        shots = re.sub(r'VoiceLine="([^"]+)",?', lambda m: m.group(0) if has_asset(m.group(1).rsplit(".", 1)[0]) else "", parts["Shots"])
        out[name] = "(Shots=%s,Settings=%s,RadioCue=%s)" % (shots, parts["Settings"], RADIO.get(name, "None"))
    return out


def map_t3d(rows):
    return "(" + ",".join("(%s, %s)" % (quoted(key), value) for key, value in rows.items()) + ")"
