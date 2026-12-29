"""ledger.py <game log> [all]   What the player gained and lost in each phase of a run, from the ledger lines of the log (part VelbertLedgerPart).
With "all" also one line per loss: when, what, where, conviction of the lie at that time (known every 20 to 30 s), seconds since the last salvo, nearest enemy.
The nearest enemy is only a hint at who did it: the game does not tell the mission who fired."""
import collections
import re
import sys

KINDS = (("rifle", "JagerTrupp|Mosin"), ("anti-tank", "Faust|Steel|PTRS"), ("scavengers", "Scaveng"), ("tanks", "Vehicle|Armored"))


def kind(name):
    return next((label for label, rule in KINDS if re.search(rule, name)), "other")


def clock(line):
    return sum(int(part) * weight for part, weight in zip(line[12:20].split("."), (3600, 60, 1)))


def main(path, wants_all=False):
    believed, broken_at, rows = "-", None, []
    phase, order, repaired = "start", ["start"], 0
    gain, loss, near, salvo, count = (collections.defaultdict(collections.Counter) for _ in range(5))
    for line in open(path, encoding="utf-8", errors="replace"):
        if "RTS_VELBERT " not in line:
            continue
        text = line.split("RTS_VELBERT ", 1)[1].rstrip()
        lit = re.findall(r"lie(\d)=lit/(\d+)%", text)
        believed = "lie %s %s %%" % lit[0] if lit else ("-" if "lie1=" in text else believed)
        if re.match(r"event \S*LieBroken", text):
            broken_at = clock(line)
        if re.match(r"event \S*(Lost|WorkshopSafe|MillLost)\b", text) and broken_at is not None:
            rows.append("%s: %.0f s after the lie broke" % (re.match(r"event (?:\S*::)?(\w+)", text)[1], clock(line) - broken_at))
        step = re.match(r"attack path=(\w+) units=(\d+)", text)
        if step:
            phase = "%s at %s" % (step[1], line[12:20])
            order.append(phase)
        elif text.startswith("repair tank="):
            gain[phase]["repaired tank"] += 1
        found = re.match(r"ledger (gain|loss) unit=(\S+) total=(\d+)", text)
        if not found:
            continue
        count[phase]["end"] = int(found[3])
        if found[1] == "gain":
            gain[phase][kind(found[2])] += 1
            continue
        loss[phase][kind(found[2])] += 1
        since, enemy, metres = re.search(r"since_salvo=(-?\d+) nearest=(\S+) metres=(-?\d+)", text).groups()
        if wants_all:
            rows.append("%s %s at %s | %s | %s s after a salvo | %s, %s m" % (line[12:20], found[2], re.search(r"at=(\S+)", text)[1], believed, since, enemy, metres))
        # Shells fly 6 s; a wounded squad may fall a little later.
        salvo[phase]["yes" if 4 <= int(since) <= 14 else "no"] += 1
        near[phase]["%s" % re.sub(r"_C_\d+$", "", enemy) if int(metres) < 90 else "nobody within 90 m"] += 1
    print("\n".join(rows))
    words = lambda counter: ", ".join("%d %s" % (number, name) for name, number in counter.most_common()) or "-"
    print("phase (until the next attack) | gained | lost | of these right after a salvo | nearest enemy when lost | army at the end")
    for name in order:
        print("%s | %s | %s | %d of %d | %s | %s" % (name, words(gain[name]), words(loss[name]), salvo[name]["yes"], sum(loss[name].values()), words(near[name]), count[name]["end"] or "-"))


main(sys.argv[1], sys.argv[2:] == ["all"])
