"""python drawn_report.py <run>: every flame squad against its bloom: factor, time from the first hurt to the death of the bloom, rays that met it,
how far the bodies stood off target, whether they were drawn, and who was still alive when the bloom died (or at the last sight of the soldiers)."""
import collections, re, sys
fights, factor = [], 5
for l in open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs/%s.log" % sys.argv[1], errors="replace"):
    m = re.search(r"exec set WarsawDeathTuning FlameDamageFactor ([\d.]+)", l)
    if m: factor = float(m.group(1))
    if "exec WAR.Death.Spill 1 1500" in l: fights.append(dict(factor=factor, men=collections.OrderedDict(), hurt=[], hp={}, dead=None, fans=[], lost=0))
    if not fights: continue
    f = fights[-1]
    m = re.search(r"WAR_FLAME ([\d.]+) (\S+) .*centre=(\S+) .*target=(\S+) body=(\S+) bodyoff=(\S+) drawn=(\d) .*rays:(.*)", l)
    if m and float(m.group(3)) < 12:
        f["men"].setdefault(m.group(5), m.group(2))
        if f["dead"] is None: f["fans"].append((float(m.group(1)), abs(float(m.group(6))), int(m.group(7)), m.group(8).count("*"), len(m.group(8).split())))
    if "WAR_FLAME_LOST" in l: f["lost"] += 1
    m = re.search(r"WAR_HURT ([\d.]+) (\S+) .*damage=(\S+) metres=(\S+) killed=(\d)", l)
    if m and float(m.group(4)) < 12:
        f["hurt"].append((float(m.group(1)), float(m.group(3))))
        if m.group(5) == "1" and f["dead"] is None: f["dead"] = float(m.group(1)); f["at_death"] = dict(f["hp"])
    m = re.search(r"WAR_MAN ([\d.]+) (\S+) health (\d+)", l)
    if m: f["hp"][m.group(2)] = int(m.group(3))
total = collections.defaultdict(list)
for n, f in enumerate(fights, 1):
    if not f["hurt"]: print("%2d factor %g: never hurt" % (n, f["factor"])); total[f["factor"]].append((None, 0)); continue
    hp = f.get("at_death", f["hp"]); alive = [hp.get(m, 0) for m in f["men"]]
    seconds = f["dead"] - f["hurt"][0][0] if f["dead"] else None
    print("%2d factor %g: %s, rays on it %d of %d, fans over 15 degrees off %d of %d, drawn %d, lost ticks %d, damage %.0f, health of the men %s" % (n, f["factor"], "%.1f s" % seconds if seconds else "NOT killed",
          sum(x[3] for x in f["fans"]), sum(x[4] for x in f["fans"]), sum(x[1] > 15 for x in f["fans"]), len(f["fans"]), sum(x[2] for x in f["fans"]), f["lost"], sum(x[1] for x in f["hurt"]), alive))
    total[f["factor"]].append((seconds, sum(a > 1 for a in alive)))
for k, v in sorted(total.items()):
    won = [s for s, _ in v if s]
    print("factor %g: %d of %d won, %s s, won with half of the men alive %d of %d" % (k, len(won), len(v), " ".join("%.0f" % s for s in sorted(won)), sum(bool(s) and a >= 1 for s, a in v), len(v)))
