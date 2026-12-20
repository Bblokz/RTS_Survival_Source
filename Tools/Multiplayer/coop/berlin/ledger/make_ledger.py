"""Generate the three Berlin worksheets from a reviewed inventory, never Content."""
import argparse
import json
import math
from pathlib import Path
import re

from resolve import GOLDEN, LEVELS, PRICES, require, resolve, scale, validate

HERE = Path(__file__).resolve().parent
INV = HERE.parents[5] / "Saved/Multiplayer/codex/berlin/inv"
FORGE = "ForgeStation"
AIR = "AirPatrol_South"
ATTACK = "RT_AttackWaves"
MUSTER = "RT_HeavyTankBattalion"
RAIL = "RY_Rail_Main"
STRIKE = "BLV_SturmovikSorties"
FACTORY = "RT_Base_Rus_Building_Factory_1"
PATROLS = {"BerlinPatrol_Central": "Centre", "BerlinPatrol_North": "North", "BerlinPatrol_South": "South"}
HQ = [13542, 44444, 0]
PTRS = "Squad_Rus_Okhotnik"
MOSIN = "Squad_Rus_Mosin"
HAZMAT = "Squad_Rus_HazmatBazooka"
FOREIGN = ("/GerCampaign/", "/GerMissions/", "/Missions/Berlin/")


def inventory(log):
    text = log.read_text(encoding="utf-8-sig")
    parts = re.split(r"BerlinInventory ([A-Fa-f0-9]{64})\b", text)
    require(len(parts) >= 3, "missing BerlinInventory")
    keys = re.findall(r"BerlinReview (\S+)", parts[-1])
    require(keys and len(keys) == len(set(keys)), "empty or duplicate inventory")
    return parts[-2], keys


def fields(text, key):
    return re.findall(r"^   " + key + r"(?:\((\d+)\))?=(.+)$", text, re.M)


def field(text, key):
    [(index, value)] = fields(text, key)
    return value


def scalar(text, key, default=None):
    match = re.search(r"\b" + key + r'="?([^,")\n]+)', text)
    if match:
        return match[1]
    require(default is not None, key)
    return default


def xyz(text):
    return [float(scalar(text, axis)) for axis in "XYZ"]


def world(actor, offset):
    pitch, yaw, roll = actor["rot"]
    require(not pitch and not roll, "expected level Berlin placement")
    angle = math.radians(yaw)
    x, y, z = (a * b for a, b in zip(offset, actor["scale"]))
    delta = (x * math.cos(angle) - y * math.sin(angle), x * math.sin(angle) + y * math.cos(angle), z)
    return [round(a + b, 4) for a, b in zip(actor["loc"], delta)]


def points(actor, text, key):
    # T3D elides unchanged CDO entries, including Central's zero spawn at index 0.
    local = {0: [0, 0, 0]} if key == "SpawnPoints" else {}
    local.update({int(i): xyz(value) for i, value in fields(text, key)})
    return [world(actor, local[i]) for i in range(len(local))]


def pick(name, **kwargs):
    return dict(type=name, spawnIndex=-1, rank=0, bUnique=False) | kwargs


def slot(names, count=1, **kwargs):
    options = [pick(name) for name in names.split()]
    return {"options": options, "count": count, "maximum": count, "growth": 0, "from": LEVELS[0]} | kwargs


def entries(text):
    result = []
    for chunk in text.split("UnitOptions=")[1:]:
        names = re.findall(r"(?:Vehicle|Squad)Subtype=(\w+)", chunk)
        item = slot(" ".join(names), int(scalar(chunk, "Count", 1)))
        for option in item["options"]:
            option["spawnIndex"] = int(scalar(chunk, "SpawnPointIndex", -1))
        result.append(item)
    return result


def recipe(source, level, group, slots, count, route="", first=0, interval=0, **timing):
    schedule = dict(firstMs=round(first * 1000), intervalMs=round(interval * 1000), watchOwner=3, **timing)
    capacity = {"Pad": 4, "Strike": 5, "Patrol": 12}.get(group, 20)
    row = dict(source=source, difficulty=level, group=group, slots=slots, points=count, waves=1,
               capacity=capacity, perSeat=min(capacity, 10), route=route, schedule=schedule,
               settings=f"{group} {source} via {route or 'local posts'} at {first}s, interval {interval}s")
    if group in ("Attack", "Muster"):
        row["factory"] = FACTORY
    return row


def rail(text, level, index):
    # USovietCounterattackSettings CDO supplies omitted wave counts, growth and squads.
    data = field(text, level)
    squads = [MOSIN, MOSIN + " " + PTRS, MOSIN + " " + PTRS + " Squad_Rus_LargePTRS",
              "Squad_Rus_RedHammer Squad_Rus_LargePTRS " + PTRS][index]
    tanks = re.search(r"TankTypes=\(([^)]+)\)", data)[1].replace(",", " ")
    pool = slot(tanks + " " + squads, int(scalar(data, "MinUnitsFirstWave")),
                maximum=int(scalar(data, "MaxUnitsFirstWave")), growth=int(scalar(data, "UnitsAddedPerWave", [1, 1, 2, 2][index])))
    row = recipe(RAIL, level, "Rail", [pool], 1, "Rail", int(scalar(data, "SecondsUntilSovietsArrive")),
                 int(scalar(data, "SecondsBetweenWaves", 70)), unloadMs=1000, departMs=6000)
    row["waves"] = int(scalar(data, "WaveCount", index + 3))
    boss = scalar(field(text, "LastWaveTank"), level + "TankClass", "")
    if boss:
        number = 1 if level == "Hard" else 2
        asset = f"Rus_Vehicle_IS-{number}_Soviet"
        require(boss.endswith(f"/{asset}.{asset}_C"), boss)
        row["boss"] = pick(f"Tank_IS_{number}", classPath=boss, bUnique=True)
    return row


def native(name, text, level, counts):
    index = min(3, LEVELS.index(level))
    base = LEVELS[index]
    if name.startswith("DA_BerlinForces_"):
        if name != "DA_BerlinForces_" + base:
            return []
        return [recipe(key, level, "Patrol", entries(field(text, "Patrols")), counts[key], route, 3)
                for key, route in PATROLS.items()]
    if name == "DA_Berlin_ResponseForce":
        return [rail(text, level, index)]
    if name == "DA_Berlin_AirPatrols":
        return [recipe(AIR, level, "Pad", entries(field(text, base)), counts[AIR], "AirPatrol",
                       float(field(text, "FirstPatrolDelaySeconds")), 240, variancePPM=100000)]
    # These exports only store deltas to the corresponding native data constructors.
    if name == "DA_Berlin_ReichstagWaves":
        armour = [[("T26", 3), ("BT7", 3)], [("T34_76", 3), ("SU_76", 2)],
                  [("T34_76", 3), ("T34_85", 2)], [("T34_85", 3), ("KV_1", 2), ("KV_2", 2)]]
        slots = [slot(PTRS, 3), slot(HAZMAT, 4 if index == 3 else 2)]
        slots.extend(slot("Tank_" + tank, count) for tank, count in armour[index])
        return [recipe(ATTACK, level, "Attack", slots, counts[ATTACK], "Reichstag", 120,
                       float(field(text, "WaveIntervalSeconds")), variancePPM=100000)]
    if name == "DA_Berlin_HeavyTankBattalion":
        tanks = ["KV_1 T28", "KV_1 T28 KV_2", "KV_1 IS_1 KV_2", "KV_1 IS_1 KV_2 KV3"][index]
        pool = slot(" ".join("Tank_" + tank for tank in tanks.split()), [6, 8, 10, 13][index])
        return [recipe(MUSTER, level, "Muster", [pool], counts[MUSTER], "Muster", 20,
                       [110, 90, 70, 60][index], waitMs=120000)]
    require(name == "DA_Berlin_SturmovikSorties", name)
    planes = slot("Aircraft_Sturmovic", [1, 2, 2, 3][index])
    return [recipe(STRIKE, level, "Strike", [planes], 1, "Runway", 120, [360, 300, 240, 180][index],
                   variancePPM=100000, spacingMs=6000, durationMs=[60000, 75000, 85000, 100000][index])]


def marker(source, key, location, yaw, parent=""):
    return dict(key=key, source=source, tags=[key], loc=location, yaw=round((yaw + 180) % 360 - 180, 4),
                overflowOf=parent)


def post_slots(data, level):
    slots = []
    for chunk in re.split(r'(?=PostId=")', data)[1:]:
        if "UnitOptions=" not in chunk:
            continue
        [item] = entries(chunk)
        item["from"] = scalar(chunk, "FromDifficulty", LEVELS[0])
        if LEVELS.index(item["from"]) > LEVELS.index(level):
            continue
        for option in item["options"]:
            option.update(post=scalar(chunk, "PostId"), adjacent=[])
        slots.append(item)
    return slots


def overflow(posts, slots):
    # All five authored garrisons are deterministic. Keep extras next to a
    # matching post, with enough separation for a squad or vehicle footprint.
    original = [s["options"][0] for s in slots if len(s["options"]) == 1]
    require(len(original) == len(slots), "review randomized guard posts")
    for extra in scale(original, 20)[len(original):]:
        options = [p for p in original if p["type"] == extra]
        option = min(options, key=lambda p: len(p["adjacent"]))
        parent = option["post"]
        base = posts[parent]
        key = parent + "_Overflow" + str(len(option["adjacent"]) + 1)
        option["adjacent"].append(key)
        if key in posts:
            continue
        distance = 850 if extra.startswith("Tank_") else 550
        x, y, z = base["loc"]
        for turn in (90, -90, 180, 0, 135, -135, 45, -45):
            angle = math.radians(base["yaw"] + turn)
            loc = [round(x + distance * math.cos(angle), 4), round(y + distance * math.sin(angle), 4), z]
            if all(math.dist(loc, p["loc"]) >= distance - 1 for p in posts.values()):
                posts[key] = marker(base["source"], key, loc, base["yaw"], parent)
                break
        require(key in posts, "no space near " + parent)


def guards(actor, text, posts, exports):
    source = FORGE if actor["label"] == "FORGE_Strongpoint" else actor["label"]
    placed = fields(text, "Posts")
    for _, value in placed:
        key = scalar(value, "PostId")
        require(key not in posts, "duplicate " + key)
        transform = value.split("Post=(", 1)[1]
        rotation, translation = transform.split("Translation=", 1)
        yaw = actor["rot"][1]
        if rotation:
            yaw += 2 * math.degrees(math.atan2(float(scalar(rotation, "Z")), float(scalar(rotation, "W"))))
        posts[key] = marker(source, key, world(actor, xyz(translation)), yaw)
    for level in LEVELS:
        data = text
        if source == FORGE:
            base = "Brutal" if level == "Ironman" else level
            data = field(exports["B_DA_BerlinForces_" + base], "ForgeStation")
        slots = post_slots(data, level)
        require(all(posts[p["post"]]["source"] == source for s in slots for p in s["options"]), source)
        overflow(posts, slots)
        yield recipe(source, level, "Guard", slots, len(placed), first=float(scalar(text, "SpawnDelay", 1)))


def routes(actors, exports):
    result, counts = {}, {}

    def add(key, legs, seat=0):
        require(key not in result and len(legs) >= 2 and all(math.isfinite(x) for p in legs for x in p), key)
        result[key] = dict(id=key, legs=legs, endsAtSoloBase=legs[-1] == HQ, start=seat)

    def branch(key, legs):
        for seat in (1, 2):
            add(key + str(seat), legs + [HQ], seat)

    for actor in actors.values():
        key = actor["label"]
        if key not in (*PATROLS, AIR, STRIKE, MUSTER, ATTACK, "SupplyPoint_Crane"):
            continue
        text = exports["A_" + actor["name"]]
        origin = actor["loc"]
        if key == "SupplyPoint_Crane":
            # SupplyPoint.cpp defaults, no relative overrides in this instance.
            branch("Truck", [world(actor, [x, 700, 0]) for x in (-1400, 0, 1400)])
            continue
        spawn = points(actor, text, "LandingPoints" if key == AIR else "SpawnPoints")
        counts[key] = len(spawn)
        if key != STRIKE:
            add("Spawn." + key, spawn if len(spawn) > 1 else spawn * 2)
        if key in PATROLS:
            path = points(actor, text, "Waypoints")
            add(PATROLS[key], path)
            branch(PATROLS[key], path)
        elif key == AIR:
            add("AirPatrol", points(actor, text, "PatrolPoints"))
        elif key == STRIKE:
            add("Runway", [origin, world(actor, xyz(field(text, "LiftOffPoint")))] + points(actor, text, "ClimbOutPoints"))
        else:
            route = "Muster" if key == MUSTER else "Reichstag"
            path = ([world(actor, xyz(field(text, "MusterPoint")))] + points(actor, text, "AttackLeadInPoints")
                    if key == MUSTER else [origin] + points(actor, text, "Waypoints"))
            add(route, path)
            branch(route, path)
    response = exports["B_DA_Berlin_ResponseForce"]
    unload = xyz(field(response, "Spawns").split("StationSpawnLocation=")[1])
    approach = [xyz(v) for _, v in fields(response, "TrainAttackRoute")]
    add("Rail", [unload] + approach)
    # The bridge prepends Schedule.Approach. Start beyond its last point.
    branch("Rail", [[(a + b) / 2 for a, b in zip(approach[-1], HQ)]])
    return result, counts


EXCLUDE = {
    "DA_Berlin_ReichstagTraining": "The Soviet skirmish controller owns production.",
    "DA_Berlin_ArrivalForce": "Player arrival formations are unscaled.",
    "LS_Berlin_SturmovikTakeOff": "Presentation sequence only.",
    "EnemySupplyPointResponse_0": "SPR_Crane is removed in the copy.",
    "EnemyAirPatrolBase_0": "Landing points only. AirPatrols supplies the payload.",
    "EnemyRunwaySortieBase_1": "Runway only. SturmovikSorties supplies the planes.",
    "EnemyBattalionMuster_0": "Muster geometry only. HeavyTankBattalion supplies the pool.",
}
GRAPHS = {
    "CellarPeople": "Burrower player reward.",
    "FieldHospital": "Medic player reward.",
    "Ju52Crash": "Survivor player reward.",
    "SupplyPoint": "Player supply reward.",
    "Patrols": "Patrol setup and tracking. Native Forces supplies the units.",
    "ResponseForce": "Alarm and wave activation. Native ResponseForce and ReichstagWaves supply units.",
    "StayUndetected": "Patrol detection and objective tracking only.",
}


def classify(origin, node, exports, actors, counts, posts):
    name = origin.split("/")[-1].split(".")[-1]
    if node:
        mission = origin.split("/")[-1].split(".")[0]
        require(node in exports["B_" + mission], "stale graph " + node)
        reason = GRAPHS[mission.removeprefix("Mission_Berlin_")]
        return "Exclude", reason, []
    if name in EXCLUDE:
        return "Exclude", EXCLUDE[name], []
    if name.startswith("MissionDivisionEntryPoint_"):
        return "Exclude", "Player division entry point.", []
    if name.startswith("EnemyWaveSpawner_"):
        return "Exclude", "Preview replaced by Native " + actors[name]["label"] + ".", []
    if name.startswith("EnemyStrongpoint_"):
        rows = list(guards(actors[name], exports["A_" + name], posts, exports))
        reason = "Placed posts with difficulty garrison from Forces." if rows[0]["source"] == FORGE else "Placed local defence."
        return "Placed", reason, rows
    rows = [row for level in LEVELS for row in native(name, exports["B_" + name], level, counts)]
    require(rows, "unclassified " + name)
    return "Native", "Use authored " + name + " composition and timing.", rows


def preflight(entries, paths):
    seen = set()
    jobs = 0
    for entry in entries:
        for row in entry["rows"]:
            key = row["source"], row["difficulty"]
            require(key not in seen and (not row["route"] or row["route"] in paths), key)
            seen.add(key)
            require(not any(p in json.dumps(row) for p in FOREIGN), "foreign row")
            validate(row)
            random = row["group"] in ("Rail", "Muster") or any(len(s["options"]) > 1 for s in row["slots"])
            for wave in range(1, row["waves"] + 1):
                # The gate uses occurrence 1, the converter uses 0.
                resolve(row, wave, GOLDEN, occurrence=1)
                jobs += 1
                if row["group"] == "Pad":
                    units = resolve(row, wave, GOLDEN, pad_fix=True)
                    if row["difficulty"] == "Normal":
                        require(sum(map(PRICES.get, units)) == 76 and len(units) == 8, "pad golden")
                    jobs += 1
                for seed in [GOLDEN, *range(100 if random else 0)]:
                    try:
                        resolve(row, wave, seed)
                    except ValueError as exc:
                        raise ValueError(f"{key} wave={wave} seed={seed} {exc}") from exc
                    jobs += 1
    sources = {*PATROLS, AIR, STRIKE, MUSTER, ATTACK, RAIL, FORGE, "RY_Strongpoint",
               "BLV_Strongpoint", "CHU_Strongpoint", "HBR_Strongpoint"}
    expected = {(source, level) for source in sources for level in LEVELS}
    require(seen == expected, str(seen ^ expected))
    return jobs


def generate(inv, log):
    revision, keys = inventory(log)
    actors = {a["name"]: a for a in json.loads((inv / "actors.json").read_text(encoding="utf-8-sig"))}
    exports = {p.stem: p.read_text(encoding="utf-8-sig") for p in (inv / "t3d").glob("*.t3d")
               if p.stem.startswith(("B_DA_", "B_Mission_", "A_Enemy", "A_BP_SupplyPoint_"))}
    for name, text in exports.items():
        if name.startswith("A_Enemy"):
            # actors.json rounds to 0.1 cm. The root export has full precision.
            root = xyz(field(text, "   RelativeLocation"))
            actor = actors[name[2:]]
            require(math.dist(root, actor["loc"]) < 0.1, "stale transform " + name)
            actor["loc"] = root
    paths, counts = routes(actors, exports)
    posts, entries = {}, []
    for key in keys:
        origin, _, node = key.partition("#")
        disposition, reason, rows = classify(origin, node, exports, actors, counts, posts)
        entries.append(dict(origin=origin, nodeId=node, revision=revision, disposition=disposition,
                            reason=reason, rows=rows))
    require(EXCLUDE.keys() <= {k.split("/")[-1].split(".")[-1] for k in keys}, "missing exclusions")
    dependencies = {path for name, text in exports.items() if name.startswith("B_")
                    for path in re.findall(r"/Game/[\w/-]+\.[\w-]+", text) if not any(p in path for p in FOREIGN)}
    ledger = dict(inventory=revision, entries=entries, dependencies=sorted(dependencies))
    return ledger, list(posts.values()), list(paths.values()), preflight(entries, paths)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", nargs="?", type=Path)
    parser.add_argument("--inv", type=Path, default=INV)
    parser.add_argument("--out", type=Path, default=HERE)
    args = parser.parse_args()
    ledger, posts, paths, jobs = generate(args.inv, args.log or args.inv / "review.log")
    args.out.mkdir(exist_ok=True, parents=True)
    for name, data in [("Berlin", ledger), ("posts", posts), ("routes", paths)]:
        (args.out / (name + ".json")).write_bytes((json.dumps(data, indent=2, allow_nan=False)
                                                   + "\n").replace("\n", "\r\n").encode())
    print(ledger["inventory"], len(ledger["entries"]), "entries", len(posts), "posts", len(paths),
          "routes", jobs, "resolved jobs")


if __name__ == "__main__":
    main()
