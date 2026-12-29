"""Can a tank be told from the street?  Brightness (0..255, as on screen) of the tank against the ground 1..3.5 m round it, plus the light-dark pattern inside its outline.
python light_read.py [raw folder] [log]   views 1_street and 4_nest, 1920x1080 and true 1280x720"""
import ast, math, os, re, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import importlib
plan = importlib.import_module(os.environ.get('LIGHT_PLAN', 'light_plan'))
R = "D:/UE5Projects/RTS_Survival/Saved/Paris/light3/"
RAW, LOG = (sys.argv[1] if len(sys.argv) > 1 else R + "raw/"), (sys.argv[2] if len(sys.argv) > 2 else R + "logs/light_shots.log")
NAMES = {}                                                              # name of a picture -> design whose places it shows
for d in plan.DESIGNS:
    for key in getattr(plan, "SUNS", {}).get(d, {"": None}):
        NAMES[d + key] = NAMES[d + key + "_calm"] = d
where = {}
for q in open(LOG, errors="ignore"):
    m = re.search(r"where (\S+) (\S+) (\d) (\[.*?\]) (-?\d+)", q)
    if m and "Squad" not in plan.UNITS[int(m[3])][0]: where[m[1], m[2], int(m[3])] = ast.literal_eval(m[4]), int(m[5])


def local(view, w, h, at, yaw):
    """For every pixel: metres along and across the tank, on a plane 1 m above its ground."""
    x, y, z, pitch, _yaw = plan.VIEWS[view]
    px, py = np.meshgrid(np.arange(w) + .5, np.arange(h) + .5)
    r, u, a = (px - w / 2) / (w / 2), (h / 2 - py) / (w / 2), math.radians(-pitch)
    dy, dz = -(math.cos(a) + u * math.sin(a)), -math.sin(a) + u * math.cos(a)
    t = (at[2] + 100 - z) / dz
    gx, gy, c, s = x + r * t - at[0], y + dy * t - at[1], math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return (gx * c + gy * s) / 100, (-gx * s + gy * c) / 100


for size, prefix in ((1920, ""), (1280, "720_")):
    for view in plan.SMALL:
        for name in NAMES:
            p = RAW + "%s%s_%s.png" % (prefix, view, name)
            if not os.path.exists(p): continue
            im = np.asarray(Image.open(p).convert("RGB"), float) @ (.2126, .7152, .0722)
            row = []
            for (d, v, n), (at, yaw) in sorted(where.items()):
                if d != NAMES[name] or v != view: continue
                f, g = local(view, im.shape[1], im.shape[0], at, yaw)
                hull = (abs(f) < 2.8) & (abs(g) < 1.4)
                ring = (abs(f) < 6.5) & (abs(g) < 4.9) & ~((abs(f) < 4.0) & (abs(g) < 2.4))
                if hull.sum() < 200: continue
                t, q = im[hull], im[ring]
                row.append("%s %3.0f/%3.0f diff %+4.0f pattern %2.0f" % (plan.UNITS[n][0].rsplit("_", 1)[1][:8], t.mean(), q.mean(), t.mean() - q.mean(), t.std()))
            print("%-5d %-8s %-9s %s" % (size, view, name, " | ".join(row)))

# riflemen: brightness of a man (0.45 m round him, 1 m up) against the ground 1..2 m round him, and the same difference counted in all three colours
men = {}
for q in open(LOG, errors="ignore"):
    m = re.search(r"LIGHT man (\S+) (\S+) (German|Russian) (sun|shade) (sun|shade) (\[.*?\])", q)
    if m: men.setdefault((m[1], m[2], m[3], m[4] if m[1] != "today" else m[5]), []).append(ast.literal_eval(m[6]))
for size, prefix in ((1920, ""), (1280, "720_")):
    for d, (v, side, kind), spots in sorted(((n, k[1:], q) for k, q in men.items() for n in NAMES if NAMES[n] == k[0]), key=lambda k: (*k[1], k[0] != "today", k[0])):
        p = RAW + "%s%s_%s.png" % (prefix, v, d)
        if not os.path.exists(p): continue
        im = np.asarray(Image.open(p).convert("RGB"), float); y, out = im @ (.2126, .7152, .0722), []
        for at in spots:
            f, g = local(v, im.shape[1], im.shape[0], at, 0); far = np.hypot(f, g); a, b = far < .45, (far > 1.1) & (far < 2.2)
            if a.sum() > 20 and b.sum() > 40: out.append((y[a].mean() - y[b].mean(), y[a].std(), np.linalg.norm(im[a].mean(0) - im[b].mean(0)), y[b].mean()))
        o = np.array(out)
        if len(o): print("%-5d %-8s %-7s in %-5s %-9s ground %3.0f  difference %4.0f  pattern %3.0f  colour difference %3.0f  (%d men)" % (size, v, side, kind, d, o[:, 3].mean(), np.abs(o[:, 0]).mean(), o[:, 1].mean(), o[:, 2].mean(), len(o)))
