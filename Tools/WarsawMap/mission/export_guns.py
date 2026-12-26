"""Writes Saved/Warsaw/defences/mission_guns.json: everything the mission code and its data put on the map for Harvest, with the places
the code really uses (Normal difficulty), and where the player lands and drives. Reads only. Places in metres, +x north, +y east; yaw 0 = north.

    python export_guns.py [game log of a start with all garrisons]
"""
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__)).replace("\\", "/")
sys.path.insert(0, HERE + "/content")
import plan

LOG = sys.argv[1] if len(sys.argv) > 1 else plan.ROOT + "/Saved/Warsaw/mission/logs/game_smoke.log"
MAP = plan.ROOT + "/Saved/Warsaw/defences/Ger_Warschau.json"
OUT = plan.ROOT + "/Saved/Warsaw/defences/mission_guns.json"
RING = "GetSpread: sunflower ring round the point"
GUARDS = {
    "g_praga": "stranded grain truck in Praga and the way to the raft chain; first contact of the mission",
    "g_junction": "rail junction (side target); a unit within 18 m keeps it from being taken",
    "g_raft": "raft chain, the narrow crossing east to island",
    "g_island": "island post: the middle of the island and the Praga ford",
    "g_n": "northern landing (barge bridge, slipway n)",
    "g_s": "southern landing (Czerniakow ford, slipway s)",
    "g_karowa": "ramp Karowa and the way from the power station up to the town",
    "g_brew": "road to the brewery yard",
    "g_weigh": "weigh station (side target); a unit within 18 m keeps it from being taken",
    "g_senat": "Senatorska road between the Old Town and the west",
    "g_spur1": "overlook above the river road",
    "g_dump": "ammunition dump (side target) in the north-west; a unit within 18 m keeps it from being taken",
    "g_gategun": "road in front of the main gate; one ZiS-3 meant to be dug in, not fed by the dump",
    "g_gate": "main gate. Its death opens the gate; when the second way opens it marches into the courtyard (point g_court)",
    "g_court": "courtyard and vault behind the walls; when it or the gate garrison dies, the late division may be called"}


def metres(spot):
    return [round(spot[0] / 100.0, 1), round(spot[1] / 100.0, 1)]


def spread(index, count, radius):
    """The same as WarsawEnemyRules::GetSpread."""
    if count <= 1:
        return 0.0, 0.0
    far, turn = radius * math.sqrt((index + 0.5) / count), math.radians(137.5 * index)
    return far * math.cos(turn), far * math.sin(turn)


def by_kind(names):
    """ScaleUnits with factor 1 puts equal units side by side, in the order in which each kind comes first."""
    return [name for kind in dict.fromkeys(names) for name in names if name == kind]


def names_of(entries):
    out = []
    for entry in entries:
        name, _, count = entry.partition("*")
        out += [name] * int(count or 1)
    return out


def moved():
    text = open(LOG, encoding="utf-8", errors="replace").read()
    text = text[:text.index("enemy_start")]
    out = {}
    for group, unit, spot in re.findall(r"post_moved group=(\w+) unit=(\d+) from=V\([^)]*\) to=V\(([^)]*)\)", text):
        parts = dict(part.split("=") for part in spot.split(", "))
        out[group, int(unit)] = metres((float(parts.get("X", 0)), float(parts.get("Y", 0))))
    return out


def ring(names, centre, radius, group="", shifts=None):
    rows = []
    for index, name in enumerate(names):
        dx, dy = spread(index, len(names), radius)
        wanted = metres((centre[0] + dx, centre[1] + dy))
        shift = (shifts or {}).get((group, index))
        rows.append({"unit": name, "fits": "gun" if re.search("Maxim|53K|Zis", name) else "squad" if "Squad" in name else "vehicle",
                     "at": shift or wanted, "ring_place": wanted, "moved_by_FindRoom": bool(shift)})
    return rows


def main():
    points, yaws, paths = plan.positions()
    forces, tuning = plan.read("forces.json"), plan.read("tuning.json")
    shifts, groups = moved(), []
    for name, row in forces["garrisons"].items():
        stand, radius = row.get("stand_at", name), row.get("radius", 1500)
        units = ring(by_kind(names_of(row["units"])), points[stand], radius, name, shifts)
        groups.append({
            "name": name, "kind": "garrison", "point": stand, "centre": metres(points[stand]), "yaw": yaws.get(name, 0.0),
            "yaw_is_set": name in yaws, "spread_m": radius / 100, "digs_in": row.get("dug_in", False), "guards": GUARDS[name],
            "how": RING + "; then FindGunRoom (guns) or FindRoom (others) moves a unit up to 10 m to freer ground (post_moved)",
            "fixed_places": "not today; possible after a small change, see 'cleanest_way'", "units": units})
    court = ring(by_kind(names_of(forces["garrisons"]["g_gate"]["units"])), points["g_court"], 1500)
    groups.append({"name": "g_gate after the second way opened", "kind": "garrison moves", "point": "g_court", "centre": metres(points["g_court"]),
                   "yaw": None, "spread_m": 15, "guards": "courtyard, together with g_court: up to 11 units in the same ring of 15 m",
                   "how": RING + " with FindRoom; its survivors march there. Same ring as g_court, so the places of both groups mix",
                   "fixed_places": "needs a second list of places", "units": court})
    spots = sorted((a for a in json.load(open(MAP)) if "WAR_CIT_GunSpot" in a.get("tags", [])), key=lambda a: a["label"])
    pits = names_of(forces["battery_pits"])
    groups.append({"name": "battery", "kind": "battery (the three gun pits)", "centre": metres(points["battery"]), "guards": "everything within 250 m; fires only while the dump stands",
                   "how": "fixed today: one pit on each map actor with the tag WAR_CIT_GunSpot, sorted by actor name, with the yaw of the actor",
                   "fixed_places": "yes, already; move or turn the tagged actors", "spread_m": 0,
                   "units": [{"unit": pit.rsplit("/", 1)[-1], "class": pit, "fits": "pit", "at": metres(a["at"]), "yaw": a["yaw"], "actor": a["label"]}
                             for pit, a in zip(pits, spots)]})
    raids = []
    for row in tuning["raids"]:
        path = paths[row["path"]]
        names = by_kind(names_of(forces["raids_by_weight"][row["weight"] - 1] if row["target"] != "Praga" else forces["praga_probe"]))
        stays = row["target"] in ("Power", "Brewery", "OldTown")
        raids.append({"name": row["path"], "target": row["target"], "start": metres(path[0]), "start_ring_m": 18, "path": [metres(p) for p in path],
                      "ends": "digs in as a road block and closes the pocket while a unit is within 40 m" if stays else "attacks the headquarters" if row["target"] == "Praga" else "stops there, then hunts freely",
                      "how": RING + " of 18 m at the start and, for the end posts, at the last point of the path; FindRoom",
                      "fixed_places": "start: yes, move the path. End posts: like the garrisons, useful for the three road blocks" if stays else "start: yes, move the path. End posts: not useful",
                      "end_posts": ring(names, path[-1], 1800)})
    late = names_of(forces["late_division"])
    raids.append({"name": "late_division", "target": "headquarters", "start": metres(paths["raid_6"][0]), "start_ring_m": 18, "path": "same as raid_6", "units": late,
                  "how": RING, "fixed_places": "no posts: it attacks the headquarters"})
    keep = {key: metres(points[key]) for key in ("truck", "hq", "vault", "weigh", "dump", "junction", "palmhouse", "pocket_brewery", "pocket_power", "pocket_oldtown",
                                                 "west_gate", "south_postern", "dz_breach", "dz_breach_2")}
    data = {
        "about": "Places in metres, x = north, y = east (world cm / 100). yaw 0 = north, 90 = east. Unit counts for Normal; NewToRTS 0.7, Hard 1.25, Brutal and Ironman 1.5 times as many.",
        "read_first": [
            "No garrison has a facing: the layout has no yaw for any g_ point, so every unit appears facing north, whatever it guards.",
            "The ring ignores sandbags, walls and roads. FindRoom then moves units only by free navigation, up to 10 m; the result can differ between two starts (gategun: 226,-188 or 232,-190).",
            "The mission puts no bunkers, sandbags or towers on the map. Those are map actors; the three ML-20 pits of the battery are the only buildings of Harvest that the code makes."],
        "source": {"places": "MapDesigner/Warsaw/warsaw_C.layout.json", "units": "Source/Tools/WarsawMap/mission/content/forces.json", "log": os.path.basename(LOG)},
        "cleanest_way": {
            "choice": "a table, not tags",
            "table": "Saved/Warsaw/defences/posts.json: {\"posts\": {group: [{\"at\": [x_cm, y_cm], \"yaw\": 0, \"fits\": \"gun|vehicle|squad\", \"sector\": \"text\"}]}} in centimetres; build_data.py writes it into DA_Warschau_Forces, field Posts of each garrison",
            "why": ["your tool that sets the sandbags can write the same row for the unit behind them, so both cannot drift apart",
                    "the table can be checked without the map (distance between posts, way to each post, side targets within 18 m)",
                    "a change of a unit's place needs no save of the map",
                    "tags work too (the battery does it), but every change needs the map, and the kind of unit would have to hide in the tag's name"],
            "rules": ["a unit takes the first free post that fits its kind; no search, no shift; the log names a post without navigation",
                      "each group needs posts for 1.5 times its units of each kind (Brutal); without enough posts the rest falls back to the ring and the log says so",
                      "weigh, dump and junction: at least one post within 18 m of the target",
                      "g_gate needs a second list for the courtyard (group name g_gate_court) that does not touch g_court",
                      "a unit that comes back from a chase turns to the yaw of its post again",
                      "bunkers or pits with a crew can stand in the same table by class; say whether they count for the death of g_gate, because that death opens the gate"]},
        "harvest_groups": groups, "raids": raids,
        "convoys": {"south_road": [metres(p) for p in paths["convoy"]], "north_road": [metres(p) for p in paths["convoy_b"]],
                    "how": "three trucks and 3 to 5 escorts drive these paths and turn in to the gate; keep them free over 16 m width"},
        "player": {
            "headquarters": metres(points["hq"]), "crossings_and_landings": [
                {"name": f["id"], "label": f.get("label", ""), "at": metres(points[f["id"]]), "width_m": f["width"] / 100}
                for f in plan.read(plan.LAYOUT)["features"] if f["kind"] in ("bridge", "ramp")],
            "roads": {name: [metres(p) for p in path] for name, path in paths.items() if name.startswith("rd_")}},
        "other_points": keep}
    army = {name: names_of(row["units"]) for name, row in forces["garrisons"].items()}
    army["g_gate_court"] = army["g_gate"]
    for row in tuning["raids"]:
        if row["path"] in plan.EXTRA_POST_LISTS:
            army[row["path"]] = names_of(forces["raids_by_weight"][row["weight"] - 1])
    data["posts_needed"] = {name: {level: {fit: [plan.fit_of(u) for u in plan.scaled(names, tuning["difficulties"][level]["EnemyUnits"])].count(fit)
                                           for fit in plan.FITS} for level in ("Normal", "Brutal")} for name, names in army.items()}
    data["battery_range"] = "250 m, measured from the mean of the living gun pits at the start of the game"
    text = json.dumps(data, indent=1, ensure_ascii=False)
    text = re.sub(r"\[\s+(-?[\d.]+),\s+(-?[\d.]+)\s+\]", r"[\1, \2]", text)
    with open(OUT, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)
    print("%d groups, %d raids, %d shifted units -> %s" % (len(groups), len(raids), len(shifts), OUT))


main()
