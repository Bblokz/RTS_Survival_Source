"""Independent Berlin subset of CoopResolve, CoopSplit and CoopPressureLedger."""
from functools import lru_cache
from pathlib import Path
import re

COOP = Path(__file__).resolve().parents[5] / "RTS_Survival/Game/Coop"
LEVELS = ("NewToRTS", "Normal", "Hard", "Brutal", "Ironman")
BALANCED = (144, 192, 252, 408, 432)
MAX_UNITS = 64
GOLDEN = 1945
ATTACK = {"Attack", "Muster", "Rail", "Strike"}
LIMITS = {"Patrol": 12, "Strike": 5, "Pad": 4}
PRICES = {}
COMBAT = set()
for name, points, num, den, combat in re.findall(
        r'Add\(TEXT\("(\w+)"\), (\d+), (\d+), (\d+), \w+, (\w+), false\);',
        next(COOP.rglob("CoopPrices.cpp")).read_text()):
    PRICES[name] = (int(points) * int(num) + int(den) // 2) // int(den)
    if combat == "true":
        COMBAT.add(name)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def validate(row):
    level = LEVELS.index(row["difficulty"])
    group = row["group"]
    require(group in ATTACK | {"Pad", "Guard", "Patrol"}, group)
    require(row["source"] and min(row[k] for k in ("points", "capacity", "perSeat")) > 0, "capacity")
    require(1 <= row["waves"] <= 64 and row["slots"], "waves or slots")
    schedule = row["schedule"]
    require(schedule["watchOwner"] == 3 and schedule.get("variancePPM", 0) < 1000000
            and all(0 <= value <= 2147483647 for value in schedule.values()), "schedule")
    maximum = int("boss" in row)
    require(not maximum or group == "Rail", "boss")
    picks = [row["boss"]] if maximum else []
    for slot in row["slots"]:
        require(slot["options"] and 0 < slot["count"] <= slot["maximum"] <= MAX_UNITS
                and 0 <= slot["growth"] <= MAX_UNITS, "slot")
        if LEVELS.index(slot["from"]) <= level:
            maximum += slot["maximum"] + (row["waves"] - 1) * slot["growth"]
        picks.extend(slot["options"])
    require(0 < maximum <= MAX_UNITS, "original capacity")
    for pick in picks:
        require(PRICES.get(pick["type"], 0) > 0, pick["type"])
        require(-1 <= pick["spawnIndex"] < row["points"] and pick["rank"] >= 0, "spawn or rank")
        if pick.get("classPath"):
            require(re.fullmatch(r"/Game/[\w/-]+\.[\w-]+_C", pick["classPath"]), "class")


def roll(row, wave, seed, occurrence=0):
    level = LEVELS.index(row["difficulty"])
    state = 2166136261
    for byte in f"1/{seed}/{level}/{occurrence}/{wave}/{row['source']}".encode():
        state = ((state ^ byte) * 16777619) & 0xffffffff

    def draw(size):
        nonlocal state
        state = (state * 1664525 + 1013904223) & 0xffffffff
        return state * size >> 32

    for slot in row["slots"]:
        if LEVELS.index(slot["from"]) > level:
            continue
        count = slot["count"] + draw(slot["maximum"] - slot["count"] + 1)
        for _ in range(count + (wave - 1) * slot["growth"]):
            yield slot["options"][draw(len(slot["options"]))]
    if wave == row["waves"] and row.get("boss"):
        yield row["boss"]


def scale(original, capacity, pad_fix=False):
    units = [p["type"] for p in original]
    total = sum(map(PRICES.get, units))
    gap = (total * 7 + 4) // 5 - total
    pool = dict.fromkeys(p["type"] for p in original if not p["bUnique"] and p["type"] in COMBAT)
    squads = [p for p in pool if p.startswith("Squad_")]
    vehicles = sorted((p for p in pool if p not in squads), key=PRICES.get, reverse=True)
    while gap > 0:
        before = gap
        for vehicle in vehicles:
            if PRICES[vehicle] <= gap:
                units.append(vehicle)
                gap -= PRICES[vehicle]
        if before == gap or (squads and gap <= 12):
            break
    if gap <= 0:
        return units
    if pad_fix:
        capacity = ((len(units) + capacity - 1) // capacity) * capacity
    fillers = []
    remaining = gap
    while remaining > 0 and squads and len(units) + len(fillers) < capacity:
        squad = squads[len(fillers) % len(squads)]
        fillers.append(squad)
        remaining -= PRICES[squad]
    if remaining > 0:
        cover = [p for p in vehicles if PRICES[p] >= gap]
        if cover:
            return units + [min(cover, key=PRICES.get)]
    while remaining > 0:
        require(squads, "missing escort")
        squad = squads[len(fillers) % len(squads)]
        fillers.append(squad)
        remaining -= PRICES[squad]
    return units + fillers


def split(units):
    # Same bucket order, authored prefix bits and lexicographic score as CoopSplit.
    buckets = {}
    seen = required = 0
    for index, name in enumerate(units):
        kind = 1 if name.startswith("Squad_") else 2 if name.startswith("Tank_") else 0
        required |= seen & kind
        seen |= kind
        prefix = buckets.setdefault((name, kind), [0])
        prefix.append(prefix[-1] | (1 << (63 - index)))
    required |= required << 2
    layer = {(0, 0, 0): (0, 0)}
    for (name, kind), prefix in buckets.items():
        following = {}
        count = len(prefix) - 1
        for take, mask in enumerate(prefix):
            flags = (kind if take else 0) | (kind << 2 if take < count else 0)
            for (cv, number, kinds), (mix, bits) in layer.items():
                key = cv + take * PRICES[name], number + take, kinds | flags
                choice = mix + abs(count - 2 * take), bits - mask
                if key not in following or following[key] > choice:
                    following[key] = choice
        require(len(following) <= 300000, "partition states")
        layer = following
    total = sum(map(PRICES.get, units))
    best = min((2 * cv - total, abs(len(units) - 2 * n), mix, bits)
               for (cv, n, kinds), (mix, bits) in layer.items()
               if kinds & required == required and 2 * cv >= total and 0 < n < len(units))
    return tuple(1 if -best[-1] & (1 << (63 - i)) else 2 for i in range(len(units)))


def subsets(pending, owner, ceiling, share):
    sets = {(0, 0): 0}
    for index, (sector, value) in enumerate(pending):
        if sector != owner:
            continue
        for (cv, count), bits in reversed(list(sets.items())):
            if cv + value <= ceiling and count < share:
                sets.setdefault((cv + value, count + 1), bits | (1 << index))
    return [(cv, count, bits) for (cv, count), bits in sets.items() if count]


def pressure(pending, limit, capacity, share):
    """Repeatedly reserve against an empty ledger, retaining C++ tie order."""
    ceiling = limit * 3 // 5
    departures = 0
    while pending:
        left, right = (sum(v for seat, v in pending if seat == owner) for owner in (1, 2))
        if (min(left, right) and max(left, right) <= ceiling and left + right <= limit
                and len(pending) <= capacity
                and max(sum(s == owner for s, _ in pending) for owner in (1, 2)) <= share):
            return departures + 1
        choices = subsets(pending, 2, ceiling, share)
        best = ()
        selected = 0
        for a, first, mask in subsets(pending, 1, ceiling, share):
            for b, second, other in choices:
                if a + b > limit or first + second > capacity or (a == left) != (b == right):
                    continue
                score = a + b, -abs((left - a) - (right - b)), -abs(a - b)
                if score > best:
                    best, selected = score, mask | other
        require(selected, f"ImpossiblePair {pending} limit={limit}")
        pending = [unit for i, unit in enumerate(pending) if not selected & (1 << i)]
        departures += 1
    return departures


@lru_cache(maxsize=4096)
def dispatch(units, level, capacity, share, swap):
    sectors = split(units)
    if swap:
        sectors = tuple(3 - seat for seat in sectors)
    counts = [sectors.count(owner) for owner in (1, 2)]
    loads = max((len(units) + capacity - 1) // capacity, (max(counts) + share - 1) // share)
    require(min(counts) >= loads, "unpaired capacity")
    pending = tuple(zip(sectors, map(PRICES.get, units)))
    return tuple(pressure(pending, BALANCED[level] + 36 * step, capacity, share) for step in range(4))


def resolve(row, wave, seed, occurrence=0, pad_fix=False):
    group = row["group"]
    capacity = min(row["capacity"], LIMITS.get(group, 20))
    share = min(10, row["perSeat"])
    if group in ATTACK:
        capacity = min(capacity, 2 * share)
    original = list(roll(row, wave, seed, occurrence))
    units = scale(original, capacity, group == "Pad" and pad_fix)
    require(0 < len(units) <= MAX_UNITS, "scaled capacity")
    if group == "Guard":
        occupied = {p["post"] for p in original}
        require(len(occupied) == len(original), "duplicate post")
        for extra in units[len(original):]:
            free = next((key for p in original if p["type"] == extra
                         for key in p["adjacent"] if key and key not in occupied), None)
            require(free, "NoAdjacentPost " + extra)
            occupied.add(free)
    if group in ATTACK:
        dispatch(tuple(units), LEVELS.index(row["difficulty"]), capacity, share, wave % 2 == 0)
    return units
