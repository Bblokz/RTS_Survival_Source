"""python band_report.py <run>: per case of make_band.py and per soldier: fans of rays, how many met the bloom, how he stood, what it cost the bloom."""
import collections, re, sys
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death/scripts"); sys.dont_write_bytecode = True
from make_band import CASES, STEP, ORDER
case = lambda t: int((t - 1) // STEP)
men, hurt, heat, lost, health = collections.defaultdict(lambda: collections.OrderedDict()), collections.defaultdict(list), collections.defaultdict(list), collections.Counter(), {}
for line in open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs/%s.log" % sys.argv[1], errors="replace"):
    m = re.search(r"WAR_FLAME ([\d.]+) (\S+) burst=(\d+) cooldown=(\S+) centre=(\S+) edge=(\S+) muzzle=(\S+) box=(\S+) yawoff=(\S+) pitch=(\S+) range=(\S+) target=(\S+) body=(\S+) bodyoff=(\S+) drawn=(\d) bones=(\d) rays:(.*)", line)
    if m:
        g = m.groups(); t = float(g[0]); men[case(t)].setdefault(g[12], []).append(dict(t=t, gun=g[1], burst=int(g[2]), centre=float(g[4]), edge=float(g[5]), muzzle=float(g[6]), box=g[7],
            yaw=float(g[8]), pitch=float(g[9]), target=g[11], body=float(g[13]), drawn=int(g[14]), bones=g[15], rays=g[16].split()))
    m = re.search(r"WAR_FLAME_LOST ([\d.]+) (\S+) .*fans=(\d)", line)
    if m: lost[case(float(m.group(1))), m.group(2)] += int(m.group(3))
    m = re.search(r"WAR_HURT ([\d.]+) (\S+) .* by=(\S+) .*damage=([\d.]+) metres=(\S+) killed=(\d)", line)
    if m: hurt[case(float(m.group(1)))].append((float(m.group(1)), m.group(2), m.group(3), float(m.group(4)), int(m.group(6))))
    m = re.search(r"WAR_HEAT ([\d.]+) (\S+) heat (\d+) -> (\d+) of (\d+) health (\S+)", line)
    if m: heat[case(float(m.group(1)))].append((float(m.group(1)), float(m.group(4)), float(m.group(6))))
    m = re.search(r"WAR_MAN ([\d.]+) (\S+) health (\d+)", line)
    if m: health[case(float(m.group(1))), m.group(2)] = int(m.group(3))
for n, (metres, look) in enumerate(CASES):
    start = 1 + n * STEP + ORDER; h = [x for x in hurt[n] if x[0] > 1 + n * STEP + 13]
    dead = next((x[0] for x in h if x[4]), None); left = heat[n][-1][2] if heat[n] else 1
    print("%d: %d m, facing %d | order %.0f s | first hurt %s | %s | damage %.0f" % (n + 1, metres, look, start, "%.1f" % h[0][0] if h else "never",
          "dead after %.1f s" % (dead - h[0][0]) if dead else "NOT dead, health left %.2f" % left, sum(x[3] for x in h)))
    for man, rs in men[n].items():
        reach = [sum(r.endswith("*") for r in x["rays"]) for x in rs]
        other = collections.Counter(re.sub(r"_\d+$", "", r.split("=")[1].split("@")[0]) for x in rs for r in x["rays"] if not r.endswith("*"))
        print("     %-26s %2d fans (%d lost), rays on it %d of %d, fans without %d | centre %.1f-%.1f edge %.1f-%.1f m, muzzle %.0f cm, box %s | muzzle off %.0f..%.0f, body off %.0f..%.0f, pitch %.0f..%.0f, drawn %d, bones %s | %d hits, his health %s | others met %s" % (
            man, len(rs), lost[n, rs[0]["gun"]], sum(reach), sum(len(x["rays"]) for x in rs), reach.count(0), min(x["centre"] for x in rs), max(x["centre"] for x in rs), min(x["edge"] for x in rs), max(x["edge"] for x in rs), rs[0]["muzzle"], rs[0]["box"],
            min(x["yaw"] for x in rs), max(x["yaw"] for x in rs), min(x["body"] for x in rs), max(x["body"] for x in rs), min(x["pitch"] for x in rs), max(x["pitch"] for x in rs), sum(x["drawn"] for x in rs), rs[-1]["bones"],
            sum(x[2] == rs[0]["gun"] for x in h), health.get((n, man)), dict(other.most_common(4))))
