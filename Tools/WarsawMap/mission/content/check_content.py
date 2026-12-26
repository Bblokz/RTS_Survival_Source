"""Tests the JSON files of this folder against the layout, the C++ headers and the cinema texts. Needs no Unreal.

    python check_content.py            prints every problem; exit code 1 when there is one
"""
import json
import math
import re
import sys

import plan

WARSAW = plan.CODE + "/Missions/Warsaw/"
FORBIDDEN = ("ghetto", "getto", "muranow", "muranów", "umschlag", "wola", "pavilion x", "pawilon x", "sturmtiger")
PROBLEMS = []


def need(condition, text):
    if not condition:
        PROBLEMS.append(text)


def code(name):
    with open(WARSAW + name, encoding="utf-8-sig") as handle:
        return handle.read()


def check_positions(points, yaws, paths):
    for name in plan.NEEDED:
        need(name in points, "the layout has no point " + name)
    for name in plan.NEEDED_PATHS:
        need(len(paths.get(name, [])) > 1, "the layout has no path " + name)
    for name in ("truck",):
        need(name in yaws, "no facing for " + name)
    for row in plan.read("tuning.json")["raids"]:
        end, near = paths[row["path"]][-1], points[row["near"]]
        need(math.dist(end, near) < 7000, "%s ends %.0f cm from %s" % (row["path"], math.dist(end, near), row["near"]))
        need(row["target"] in plan.enum_names("Missions/Warsaw/Rules/WarsawTypes.h", "EWarsawRaidTarget"), "raid target " + row["target"])
    half = (31000, 37500)
    for name, (x, y) in points.items():
        if name.startswith(("cp_", "g_", "slip_", "dz_")):
            need(abs(x) <= half[0] and abs(y) <= half[1], "%s lies outside the playable area" % name)


def known_units():
    header = "Units/Enums/Enum_UnitType.h"
    return set(plan.enum_names(header, "ETankSubtype") + plan.enum_names(header, "ESquadSubtype"))


def check_units(where, entries, known):
    names = plan.units(entries)
    need(names, where + " is empty")
    for name in names:
        need(name in known, "%s: no unit type %s" % (where, name))
        need("SturmTiger" not in name, where + ": no Sturmtiger in Warsaw")


def check_forces(points, known):
    forces, weights = plan.read("forces.json"), [row["weight"] for row in plan.read("tuning.json")["raids"]]
    for name, row in forces["garrisons"].items():
        need(name in points, "garrison %s is no point" % name)
        need(row.get("stand_at", name) in points, "garrison %s stands at an unknown point" % name)
        check_units("garrison " + name, row["units"], known)
    for name in points:
        need(not name.startswith("g_") or name in forces["garrisons"], "guard point %s has no garrison" % name)
    need(len(forces["raids_by_weight"]) >= max(weights), "raids_by_weight has too few entries")
    for index, entries in enumerate(forces["raids_by_weight"]):
        check_units("raid weight %d" % (index + 1), entries, known)
    check_units("praga probe", forces["praga_probe"], known)
    check_units("late division", forces["late_division"], known)
    stations = [n.lower() for n in plan.enum_names("Enemy/Convoy/ConvoyTypes.h", "EConvoyStation")]
    for tier in forces["convoy"]["tiers"]:
        for unit, station in tier["escorts"]:
            check_units("convoy tier " + tier["name"], [unit], known)
            need(station.replace("_", "") in stations, "convoy station " + station)


def check_posts(points, paths):
    """What must be right is a problem; what only makes a unit stand in the ring or close to another one is a note."""
    lists, forces, tuning = plan.posts(), plan.read("forces.json"), plan.read("tuning.json")
    if not lists:
        print("note: no posts.json yet, every garrison stands in its ring")
        return
    guards = forces["garrisons"]
    army = {name: plan.units(row["units"]) for name, row in guards.items()}
    army["g_gate_court"] = army["g_gate"]
    for row in tuning["raids"]:
        if row["path"] in plan.EXTRA_POST_LISTS:
            army[row["path"]] = plan.units(forces["raids_by_weight"][row["weight"] - 1])
    for name, rows in lists.items():
        need(name in army, "posts: no group is called " + name)
        for number, row in enumerate(rows, 1):
            where = "posts %s %d" % (name, number)
            need(row.get("fits") in plan.FITS, where + ": fits must be gun, vehicle or squad")
            x, y = row["at"]
            need(abs(x) <= 31000 and abs(y) <= 37500, where + " lies outside the playable area")
            need(max(abs(x), abs(y)) > 400 or name not in guards, where + ": metres instead of centimetres?")
            need(isinstance(row.get("yaw"), (int, float)), where + " has no yaw")
    for name in guards:
        if name not in lists:
            print("note: %s has no posts, it stands in its ring" % name)
    if PROBLEMS:
        return
    check_post_use(points, paths, lists, army, guards, tuning)
    check_post_room(lists)


def check_post_use(points, paths, lists, army, guards, tuning):
    for name, rows in lists.items():
        for level, values in tuning["difficulties"].items():
            names = plan.scaled(army[name], values["EnemyUnits"])
            taken = plan.take_posts(rows, names)
            missing = [unit for unit, post in zip(names, taken) if post is None]
            if missing and level in ("Normal", "Brutal"):
                print("note: %s on %s: no post for %s" % (name, level, ", ".join(missing)))
            site = guards.get(name, {}).get("stand_at")
            if site in ("weigh", "dump", "junction"):
                near = any(post and math.dist(post["at"], points[site]) < 1700 for post in taken)
                need(near, "%s on %s: no used post within 17 m of %s, so it can be taken unopposed" % (name, level, site))
        if name.startswith("raid_"):
            far = max(math.dist(row["at"], paths[name][-1]) for row in rows)
            need(far < 4000, "%s: a post is %.0f m from the end of its path; the road counts as blocked only within 40 m" % (name, far / 100))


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
    garrisons, n = plan.read("forces.json")["garrisons"], plan.numbers()
    names = [row["name"] for row in plan.checkpoints()]
    need(len(names) == len(set(names)) and len(names) >= 14, "checkpoint names")
    sites = plan.enum_names("Missions/Warsaw/Rules/WarsawTypes.h", "EWarsawSite")
    for row in plan.checkpoints():
        name = row["name"]
        need(row["point"] in points, "%s: no point %s" % (name, row["point"]))
        need(set(row["dead"]) <= set(garrisons), name + ": unknown dead garrison")
        need(set(row["sites"]) <= set(sites), name + ": unknown site")
        for unit in row["force"]:
            check_units(name, [unit], known)
        check_story(row, n)


def check_story(row, n):
    """A checkpoint must be a minute that play can reach."""
    name, held = row["name"], row["held"] >= 0
    need((row["stage"] == "Pockets") == (held and not row["breached"]), name + ": stage and landing do not fit")
    need((row["stage"] == "Citadel") == row["breached"], name + ": stage and breach do not fit")
    need(row["stage"] != "Vistula" or (row["hq"] and row["grain_truck"]) or row["clock"] >= n["PragaSeconds"], name + ": Praga is not over")
    need(not held or "g_island" in row["dead"] or row["clock"] - row["held"] < 1, name + ": the island post still blocks the crossing")
    opened = row["dug"] >= n["DigSeconds"] and row["clock"] - row["burned"] >= n["SecondWayEarliestSeconds"]
    need(not row["second_way"] or opened, name + ": the second way is not dug yet")
    need(row["second_way"] or not row["breached"] or "g_gate" in row["dead"], name + ": who opened the gate?")
    need(row["burned"] < row["vault"], name + ": the vault has burnt down")
    for site, guard in (("AmmoDump", "g_dump"), ("WeighStation", "g_weigh"), ("RailJunction", "g_junction")):
        need((site in row["sites"]) == (guard in row["dead"]), "%s: %s and %s do not fit" % (name, site, guard))
    for pocket, state in row["pockets"].items():
        need(not state["bIsBlocked"] or state["Life"] != "Fallen", "%s: %s is blocked and fallen" % (name, pocket))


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
    header, base = code("Stages/WarsawStage.h"), open(plan.CODE + "/Missions/MissionClasses/MissionBase/MissionBase.h", encoding="utf-8-sig").read()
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
    """Every message the code can say has words, and no text names a place this mission must not name."""
    said = set(re.findall(r'TEXT\("(Warsaw_\w+?)"\)', code("Hud/WarsawTalk.cpp")))
    for name in sorted(said):
        full = [name + pocket for pocket in plan.POCKETS] if name.endswith("_") else [name]
        for group in full:
            need(group in cues, "the code says %s, but there is no such message" % group)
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
    check_posts(points, paths)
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
