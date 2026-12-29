"""Tests the JSON files of this folder against the layout, the C++ headers and the cinema texts. Needs no Unreal.

    python check_content.py            prints every problem; exit code 1 when there is one
"""
import json
import math
import re
import sys

import plan

VELBERT = plan.MISSION_CODE
# VelbertMission.md, section 6, and names of other missions that a copied file could still hold.
FORBIDDEN = ("krupp", "barrack", "nazi", "ghetto", "harvest", "warsaw", "vistula")
PROBLEMS = []


def need(condition, text):
    if not condition:
        PROBLEMS.append(text)


def code(name):
    with open(VELBERT + name, encoding="utf-8-sig") as handle:
        return handle.read()


def check_positions(points, yaws, paths):
    for name in plan.NEEDED:
        need(name in points, "the layout has no point " + name)
    for name in plan.NEEDED_PATHS:
        need(len(paths.get(name, [])) > 1, "the layout has no path " + name)
    for name, (x, y) in points.items():
        inside = abs(x) <= plan.HALF[0] and abs(y) <= plan.HALF[1]
        need(inside or not name.startswith(("cp_", "g_")), "%s lies outside the playable area" % name)
    for index, lie in enumerate(plan.WORKS, 1):
        road = paths["attack_%d" % index]
        need(math.dist(road[-1], points[lie]) < plan.ring_radii()[index - 1], "attack_%d ends outside the ring" % index)
        need(plan.HALF[1] - max(abs(road[0][1]), abs(road[0][0]) + 7500) < 1000, "attack_%d does not begin at the edge" % index)
    check_ranges(points)
    check_baskets(points)
    check_heights(paths)
    check_flights(points)


def check_ranges(points):
    """The layout promises: every gun place reaches its lie, and only the first one reaches the workshop and its mills."""
    reach = plan.numbers()["RangeCm"]
    for index, guns in enumerate(plan.GUN_PLACES):
        need(math.dist(points[guns], points["lie_%d" % (index + 1)]) <= reach, "%s does not reach its lie" % guns)
        # A target is in range when the nearest of the three howitzers reaches it.
        for mill, at in enumerate(plan.mills(), 1):
            far = min(math.dist(pad, at) for pad in plan.pads()[3 * index:3 * index + 3])
            need((far <= reach) == (index == 0), "mill %d is %.0f m from the nearest howitzer of %s, the range is %.0f m" %
                 (mill, far / 100.0, guns, reach / 100.0))


def check_heights(paths):
    """No order may lead into the stream or the quarry lakes: their beds lie 8 m down and vehicles cannot stand there."""
    places = [("%s point %d" % (name, n), p) for name, path in paths.items() if name != "dark_zone" for n, p in enumerate(path, 1)]
    places += [(name, p) for name, p in plan.read("tuning.json")["spots"].items()]
    places += [("%s post %d" % (name, n), row["at"][:2]) for name, rows in plan.posts().items() for n, row in enumerate(rows, 1)]
    for name, at in places:
        up = plan.height(*at)
        need(up is None or up > -100.0, "%s at (%.0f, %.0f) lies %.1f m down" % (name, at[0], at[1], -(up or 0.0) / 100.0))


def check_baskets(points):
    """A salvo on a basket must not reach the howitzers: their loss breaks the lie."""
    lists = plan.posts()
    for index, basket in enumerate(plan.PLACES[4:]):
        near = min(math.dist(points[basket], row["at"]) for row in lists[plan.GUN_PLACES[index]])
        need(near > plan.numbers_of("Data/VelbertData.h", "BatterySpread") + plan.numbers_of("Data/VelbertData.h", "BatteryBlast"),
             "%s: a gun or escort stands %.0f m from it, inside the salvo" % (basket, near / 100.0))


def check_flights(points):
    lines, sight = plan.flight_lines(), plan.numbers()["SightCm"]
    seen = {n: {p for p in plan.PLACES if plan.distance_to_road(points[p], line) <= sight} for n, line in enumerate(lines, 1)}
    print("lines see: " + "; ".join("%d %s" % (n, ", ".join(sorted(s))) for n, s in seen.items()))
    for stage, row in plan.read("tuning.json")["flights"].items():
        need(stage in plan.STAGE_ORDER and all(1 <= n <= len(lines) for n in row), "flights of " + stage)
        wanted = {"Lie1": "lie_1", "Lie2": "lie_2", "Lie3": "lie_3"}.get(stage, "workshop")
        need(any(wanted in seen[n] for n in row), "%s: no flight sees %s" % (stage, wanted))


def known_units():
    header = "Units/Enums/Enum_UnitType.h"
    return set(plan.enum_names(header, "ETankSubtype") + plan.enum_names(header, "ESquadSubtype"))


def check_units(where, entries, known):
    names = plan.units(entries)
    need(names, where + " is empty")
    for name in names:
        need(name in known, "%s: no unit type %s" % (where, name))
        need("SturmTiger" not in name, where + ": no Sturmtiger")


def check_forces(points, known):
    forces = plan.read("forces.json")
    for name, row in forces["garrisons"].items():
        need(name in points, "garrison %s is no point" % name)
        check_units("garrison " + name, row["units"], known)
    for name in points:
        need(not name.startswith("g_") or name in forces["garrisons"], "guard point %s has no garrison" % name)
    for key in ("attacks", "small_attacks"):
        need(len(forces[key]) == plan.LIES, key + ": one list per lie")
        for index, entries in enumerate(forces[key], 1):
            check_units("%s %d" % (key, index), entries, known)
    for key in ("division", "division_reserve", "howitzers", "howitzer_escort", "ammo_truck", "column", "rescue_squad"):
        check_units(key, forces[key], known)
    need(len(plan.units(forces["howitzers"])) == 3 and len(plan.units(forces["column"])) == 6, "three howitzers, six vehicles in the column")


def check_posts(points):
    """What must be right is a problem; what only makes a unit stand in the ring or close to another one is a note."""
    lists, forces = plan.posts(), plan.read("forces.json")
    army = {name: plan.units(row["units"]) for name, row in forces["garrisons"].items()}
    army.update({name: plan.units(forces["howitzers"]) + plan.units(forces["howitzer_escort"]) for name in plan.GUN_PLACES})
    need(set(lists) == set(army), "posts.json and the groups differ: %s" % (set(lists) ^ set(army)))
    for name, rows in lists.items():
        for number, row in enumerate(rows, 1):
            where = "posts %s %d" % (name, number)
            need(row.get("fits") in plan.FITS and isinstance(row.get("yaw"), (int, float)), where + ": fits or yaw")
            need(abs(row["at"][0]) <= plan.HALF[0] and abs(row["at"][1]) <= plan.HALF[1], where + " lies outside the playable area")
        for kind in plan.FITS:
            wanted, there = sum(plan.fit_of(u) == kind for u in army.get(name, [])), sum(row["fits"] == kind for row in rows)
            need(there >= wanted, "%s: %d posts for %d of kind %s" % (name, there, wanted, kind))
    check_post_room(lists)


def check_post_room(lists):
    room = {"gun": 350, "vehicle": 400, "squad": 280}
    # The courtyard garrison may be dead when the gate garrison comes, but both can stand there.
    every = [(name, number, row) for name, rows in lists.items() for number, row in enumerate(rows, 1)]
    for index, (name, number, row) in enumerate(every):
        for other, count, second in every[index + 1:]:
            apart, wanted = math.dist(row["at"], second["at"]), room[row["fits"]] + room[second["fits"]]
            if apart < wanted:
                print("note: %s %d (%s) and %s %d (%s) are %.1f m apart, %.1f m is the room they need"
                      % (name, number, row["fits"], other, count, second["fits"], apart / 100, wanted / 100))


def check_checkpoints(points, known):
    garrisons, rows = plan.read("forces.json")["garrisons"], plan.checkpoints()
    names = [row["name"] for row in rows]
    need(len(names) == len(set(names)), "checkpoint names")
    need({row["stage"] for row in rows} == set(plan.STAGE_ORDER), "a stage without a checkpoint")
    header = "Missions/Velbert/Rules/VelbertTypes.h"
    sites, dummies = plan.enum_names(header, "EVelbertSite"), plan.enum_names(header, "EVelbertDummy")
    for row in rows:
        name = row["name"]
        need(row["point"] in points, "%s: no point %s" % (name, row["point"]))
        need(set(row["dead"]) <= set(garrisons), name + ": unknown dead garrison")
        need(set(row["sites"]) <= set(sites), name + ": unknown site")
        need(len(row["dummies"]) == plan.DUMMIES and set(row["dummies"]) <= set(dummies), name + ": dummies")
        need(row["stage"] == "DarkStart" or "g_control" in row["dead"], name + ": the bunker is ours, but its garrison lives")
        need(set(row["lost_mills"]) <= {1, 2, 3} and len(set(row["lost_mills"])) < 3, name + ": lost mills are up to two numbers from 1 to 3")
        need(row["stage"] == "HoldWorkshop" or not row["guns_destroyed"], name + ": without howitzers the lie is broken")
        need(row["clock"] >= row["stage_clock"], name + ": the stage is older than the mission")
        for unit in row["force"]:
            check_units(name, [unit], known)


def names_in(value, key, out):
    """Every value of this field anywhere in a graph."""
    if isinstance(value, dict):
        if key in value:
            out.append(value[key])
        for entry in value.values():
            names_in(entry, key, out)
    elif isinstance(value, list):
        for entry in value:
            names_in(entry, key, out)
    return out


def check_graph(row, points, cues, films):
    header, base = code("Stages/VelbertStage.h"), open(plan.CODE + "/Missions/MissionClasses/MissionBase/MissionBase.h", encoding="utf-8-sig").read()
    icons = plan.enum_names("GameUI/MiniMap/CustomIcons/MinimapIconTypes.h", "EMinimapIconType")
    events, where = row["graph"]["events"], "stage " + row["suffix"]
    custom = [e["custom"] for e in events if "custom" in e]
    for event in events:
        name = event.get("custom") or event.get("event")
        need(event.get("comment"), "%s: %s has no comment" % (where, name))
        found = re.search(r"BlueprintImplementableEvent[^\n]*\n\s*void %s\(([^)]*)\)" % name, header)
        need("custom" in event or found, "%s: no event %s" % (where, name))
        for parameter in names_in(event, "param", []):
            need(found and re.search(r"\b%s\b" % parameter, found.group(1)), "%s: %s has no %s" % (where, name, parameter))
    for call in names_in(events, "call", []):
        need(call in custom or re.search(r"\b%s\(" % call, header + base), "%s: no function %s" % (where, call))
    for then in [step["then"] for step in _waits(events)]:
        need(then in custom, "%s: a wait leads to %s" % (where, then))
    for cue in names_in(events, "Cue", []):
        need(cue in cues, "%s: no message %s" % (where, cue))
    for film in names_in(events, "Film", []):
        need(isinstance(film, dict) or film in films, "%s: no film %s" % (where, film))
    for point in names_in(events, "PointId", []):
        need(point in points, "%s: no point %s" % (where, point))
    for icon in names_in(events, "Icon", []):
        need(icon in icons, "%s: no icon %s" % (where, icon))
    for field in row["class"]:
        need(re.search(r"\b%s\b" % field, header), "%s: no property %s" % (where, field))


def _waits(value):
    if isinstance(value, dict):
        return ([value] if "wait" in value else []) + [w for entry in value.values() for w in _waits(entry)]
    return [w for entry in value for w in _waits(entry)] if isinstance(value, list) else []


def check_words(cues, films):
    """Every message the code can say has words, and no text names what this mission must not name."""
    said = set(re.findall(r'TEXT\("(Velbert_\w+)"\)', code("Hud/VelbertTalk.cpp") + code("Hud/VelbertScreenPart.cpp")))
    for name in sorted(said):
        need(name in cues or any(cue.startswith(name) for cue in cues), "the code says %s, but there is no such message" % name)
    spoken = set(re.findall(r"RadioCue=(\w+)\)", " ".join(films.values()))) | said
    silent = sorted(cue for cue in cues if not any(cue.startswith(name) for name in spoken) and not cue.startswith("Velbert_Film"))
    print("note: messages nobody says: " + ", ".join(silent))
    for name, text in films.items():
        radio = re.search(r"RadioCue=(\w+)\)$", text).group(1)
        need(radio == "None" or radio in cues, "film %s: no message %s" % (name, radio))
    files = [plan.CINEMA + "/" + n for n in ("lines.json", "stages.json", "shots.json")]
    files += [plan.HERE + "/" + n for n in ("stages.json", "checkpoints.json", "forces.json", "tuning.json")]
    for path in files:
        for line in _strings(plan.read(path)):
            for word in FORBIDDEN:
                need(not re.search(r"\b%s" % re.escape(word), line.lower()), "%s names %s: %s" % (path.split("/")[-1], word, line[:80]))


def _strings(value):
    if isinstance(value, str):
        return [value]
    entries = value.values() if isinstance(value, dict) else value if isinstance(value, list) else []
    return [text for entry in entries for text in _strings(entry)]


def main():
    points, yaws, paths = plan.positions()
    known, cues, films, stages = known_units(), plan.cues(), plan.films(), plan.stages()
    check_positions(points, yaws, paths)
    check_forces(points, known)
    check_posts(points)
    check_checkpoints(points, known)
    suffixes = [row["suffix"] for row in stages]
    for row in stages:
        need(row["after"] is None or suffixes.index(row["after"]) < suffixes.index(row["suffix"]), row["suffix"] + " stands before its trigger")
        need(row["trigger"] != "near" or (row["centre"] and row["radius"]), row["suffix"] + ": near what?")
        check_graph(row, points, cues, films)
    check_words(cues, films)
    for problem in PROBLEMS:
        print("PROBLEM " + problem)
    print("%s: %d points, %d paths, %d checkpoints, %d stages, %d messages, %d films" % (
        "FAILED" if PROBLEMS else "ok", len(points), len(paths), len(plan.checkpoints()), len(stages), len(cues), len(films)))
    return 1 if PROBLEMS else 0


if __name__ == "__main__":
    sys.exit(main())
