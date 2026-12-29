"""battle_report.py <game log>   One battle in a few lines: times from the first order, losses by place and by nearest enemy, the way it went."""
import re, sys, collections
def seconds(line):
    m = re.match(r"\[\d+\.\d+\.\d+-(\d+)\.(\d+)\.(\d+):(\d+)", line)
    return int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) + int(m[4]) / 1000 if m else None
start, losses, marks, last, first_army = None, [], [], "", None
sums, before = {}, []
kills = {"1": collections.Counter(), "2": collections.Counter()}
for line in open(sys.argv[1], encoding="utf-8", errors="ignore"):
    if "RTS_WARSAW" not in line:
        continue
    now, text = seconds(line), line.split("RTS_WARSAW ", 1)[1].strip()
    if text.startswith("script [State]") and start is None: before = [text]
    if text.startswith("battle damage_to="): sums[text[17]] = text[19:]
    if text.startswith("script [Go "): start, losses, marks, first_army, last, kills = None, [], [], None, "", {"1": collections.Counter(), "2": collections.Counter()}
    if text.startswith("script [Fight") or start is None and re.match(r"script \[Reinforce \S+ hq", text):  # the hold runs have no Fight
        start = now; marks.append((0, text[:120]))
    if start is None or now is None:
        continue
    t = now - start
    if text.startswith("battle lost="):
        m = re.match(r"battle lost=(\S+) at=\((-?\d+), (-?\d+)\) near=(.*)", text)
        near = re.findall(r"(\S+) (\d+) m", m[4])
        losses.append((t, m[1], (int(m[2]), int(m[3])), near))
    elif text.startswith("battle killed="):
        m = re.match(r"battle killed=(\S+) of=(\d) by=(\S+) of=(-?\d+)", text)
        if m: kills.setdefault(m[2], collections.Counter())[(re.sub(r"(_C)?_\d+$", "", m[3]), "vehicle" if re.search("Vehicle|Tank|Armored", m[1]) else "soldier or gun")] += 1
    elif re.match(r"(event (Breached|Won|Lost|LateDivision|SiloLost|GateGarrison|PocketFallen)|garrison_dead|battery ammo|fight (reserve|joined|waits for|goes on|hurt)|script \[Join|result |poles_awake)", text):
        marks.append((t, text[:110]))
    elif text.startswith("battle units="):
        last = text
        first_army = first_army or text
print("army at the start: %s" % first_army); print("army at the end:   %s" % last)
for t, text in marks: print("  %4.0f s  %s" % (t, text))
short = lambda n: re.sub(r"(_C)?_\d+$", "", n)
print("losses %d" % len(losses))
for t, unit, at, near in losses: print("  %4.0f s  %-34s at %s  near %s" % (t, short(unit), at, ", ".join("%s %s m" % (short(n), d) for n, d in near)))
count = collections.Counter(short(n[0][0]) for _, _, _, n in losses if n)
print("nearest enemy at a loss: " + ", ".join("%s %d" % c for c in count.most_common(6)))
for side, what in (("1", "killed the player's"), ("2", "killed the enemy's")):
    print("%s: %s" % (what, ", ".join("%s %d %ss" % (who, n, kind) for (who, kind), n in kills[side].most_common(12))))
for text in before: print("state at the first order: " + " ".join(re.findall(r"(?:Brewery|Power|OldTown|sites|second|clock)=\S*", text)))
for side, what in (("1", "damage to the player by"), ("2", "damage to the enemy by")): print("%s: %s" % (what, sums.get(side, "-")[:700]))
