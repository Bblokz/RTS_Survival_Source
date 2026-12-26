"""Cameras for map_game.sh, from placed.json.  views <what>: camera string;  sheet <what> <run name>: pairs 2 s apart;  cost <run name>: medians.
what = kinds (one per kind, 30 m up at 60 degrees), wide (the busiest places at the widest zoom: arm 52 m, 58 degrees down, as in terrain's warsaw_shots.py), all (both), "x,y;x,y" """
import json, math, os, re, statistics as st, sys
R = "D:/UE5Projects/RTS_Survival/Saved/"; P = []
def read(): P[:] = json.load(open(R + "Warsaw/livingcity/placed.json"))["actors"]
read()
WIDE = [("theatre", 5200, -17200), ("oldtown", 7300, -12600), ("saxon", -400, -28500), ("napoleon", -9900, -14300), ("central", -17600, -24000), ("brewery", -13500, -27500), ("power", -10800, -2600), ("dump", 24500, -33500), ("castle", -1500, -12200), ("praga", -7500, 23800), ("steamer", -9300, 9800), ("west", 6500, -31500)]


def ground(x, y): near = min((o for o in P if not o["bp"].startswith("ATM:C")), key=lambda o: math.dist(o["at"][:2], (x, y))); return 1200.0 if y < -7500 else 0.0 if abs(near["at"][2]) > 700 else near["at"][2]
def cam(name, x, y, z, up, pitch): return name, (x, y + up / math.tan(math.radians(pitch)), z + up), -pitch


OVERVIEW = ("21_overview_east", (-9000, 62000, 26000), -27, -82)


def named():
    """Terrain's pictures that the critic asked for, as the game camera sees them (arm 52 m), and the overview."""
    import sites; want = ("01_hq", "08_power", "10_old_town", "11_royal_route", "12_main_gate"); return [(n, *sites.camera(x, y, p, w)) for n, x, y, p, w in sites.NAMED if n in want] + [OVERVIEW]


def cameras(what):
    if what == "all": return cameras("wide") + cameras("kinds")
    if what == "wide": return [cam(n, x, y, ground(x, y), 4410, 58) for n, x, y in WIDE]
    if what == "kinds":
        seen, out = set(), []
        for o in P:
            kind = o["bp"].replace("BP_WAR_LCT_", "").replace("ATM:", "")
            if kind in seen or kind in ("Coo", "GullCall", "StackWind", "Flames"): continue
            seen.add(kind); x, y, z = o["at"]; out.append(cam(kind, x, y, z, 2400 if "Flock" not in kind else 4200, 60))
        return out
    return [cam("at", *map(float, s.split(",")), ground(*map(float, s.split(","))), 2600, 60) for s in what.split(";")]


ACT = sys.argv[1] if __name__ == "__main__" else ""
if ACT == "views": print(";".join("%d,%d,%d,%d,-90" % (*c[1], c[2]) for c in cameras(sys.argv[2])))
elif ACT == "sheet":
    from PIL import Image, ImageChops, ImageDraw
    name, cams = sys.argv[3], cameras(sys.argv[2]); S = R + "PerfAudit/Shots/" + name; out = R + "Warsaw/livingcity/shots/" + name; os.makedirs(out, exist_ok=True)
    for i, c in enumerate(cams):
        f = [S + "_view%d%s.png" % (i, t) for t in ("_var1", "_var2")]
        if not all(map(os.path.exists, f)): print("missing", f); continue
        a, b = (Image.open(q).convert("RGB") for q in f); d = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 20 else 0); s = Image.new("RGB", (a.width * 2, a.height)); s.paste(a, (0, 0)); s.paste(b, (a.width, 0))
        share = 100 * sum(d.histogram()[255:]) / (a.width * a.height); ImageDraw.Draw(s).text((12, 8), "%s   left: first frame, right: 2 s later. changed pixels %.2f %%" % (c[0], share), fill=(255, 255, 0)); s.save("%s/%02d_%s.jpg" % (out, i, c[0]), quality=88); print("%-18s changed %.2f %%" % (c[0], share))
elif ACT == "cost":
    rows, names = {}, ["theatre", "oldtown", "saxon", "power"]
    for line in open(R + "Logs/PerfProbe_%s.log" % sys.argv[2], encoding="utf-8", errors="ignore"):
        m = re.search(r"step view=(\d+) variant=(\d+) repeat=(\d+) gpu_median=([\d.]+) gpu_p90=[\d.]+ game=([\d.]+) render=([\d.]+)", line)
        if m: rows[tuple(map(int, m.groups()[:3]))] = tuple(map(float, m.groups()[3:]))
    out = {}
    for v, name in enumerate(names):
        for k, what in enumerate(("gpu", "game", "render")):
            for label, a, b in (("whole set", 0, 2), ("smoke and fire", 0, 1)):
                d = sorted(rows[(v, a, r)][k] - rows[(v, b, r)][k] for r in range(1, 9) if (v, a, r) in rows and (v, b, r) in rows); s = [rows[(v, a, r)][k] for r in range(1, 9) if (v, a, r) in rows]
                if d: out["%s %s %s" % (name, what, label)] = dict(shown=st.median(s), costs=round(st.median(d), 3), low=round(d[0], 3), high=round(d[-1], 3)); print("%-9s %-6s %-15s shown %6.2f ms   costs %+.3f ms (%+.3f to %+.3f, %d pairs)" % (name, what, label, st.median(s), st.median(d), d[0], d[-1], len(d)))
    json.dump(out, open(R + "Warsaw/livingcity/shots/cost.json", "w"), indent=1)
