import glob, json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import living2_count as C
R = "D:/UE5Projects/RTS_Survival/Saved/"


def cameras(what):
    if what == "12": return [(v[0], (v[1], v[2] + v[3] / math.tan(math.radians(v[4])), max(-300, min(C.height(v[1], v[2]), 400)) + v[3]), -v[4]) for v in C.VIEWS]
    if what == "kinds":
        seen, out = set(), []
        for p in json.load(open(R + "Paris/living2/placed2.json"))["placed"]:
            if p["kind"] in seen or p["kind"] in C.KINDS_OLD or p["kind"] in ("TowerIron", "NaveWind", "BridgeWind", "MetroEmpty"): continue
            seen.add(p["kind"]); x, y, z = p["at"]
            if "ellipse" in p: out.append((p["kind"], (x, y + 1530, 4200), -70)); continue          # the whole path, inside the game's zoom range
            g = z if p["kind"] in ("ZincSheet", "StorkNest") else z - 700 if p["kind"] in ("WallBanner", "Curtain") else z
            out.append((p["kind"], (x, y + 1030, g + 2820), -70))
        return out
    return [(s, (float(s.split(",")[0]), float(s.split(",")[1]) + 1030, 2820 + C.height(*map(float, s.split(",")[:2]))), -70) for s in what.split(";")]


if sys.argv[1] == "bright":
    from PIL import Image, ImageStat
    p = R + "PerfAudit/Shots/" + sys.argv[2] + "_view0_var1.png"; v = ImageStat.Stat(Image.open(p).convert("L")).mean[0] if os.path.exists(p) else -1
    print("first picture: mean brightness %.1f of 255 %s" % (v, "ok" if v > 12 else "TOO DARK or missing: job stopped")); sys.exit(0 if v > 12 else 1)
elif sys.argv[1] == "views": print(";".join("%d,%d,%d,%d,-90" % (*c[1], c[2]) for c in cameras(sys.argv[2])))
else:
    from PIL import Image, ImageChops, ImageDraw
    name, cams = sys.argv[3], cameras(sys.argv[2]); S = R + "PerfAudit/Shots/" + name; out = R + "Paris/living2/shots/" + name; os.makedirs(out, exist_ok=True)
    print(sorted(os.path.basename(f) for f in glob.glob(S + "_view*"))[:6], "...")
    for i, c in enumerate(cams):
        f = [S + "_view%d%s.png" % (i, t) for t in ("_var1", "_var2")]
        if not all(map(os.path.exists, f)): print("missing", f); continue
        a, b = (Image.open(q).convert("RGB") for q in f); d = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 28 else 0)
        s = Image.new("RGB", (a.width * 2, a.height)); s.paste(a, (0, 0)); s.paste(b, (a.width, 0)); ImageDraw.Draw(s).text((12, 8), "%s   left: first frame, right: 2 s later. changed pixels %.2f %%" % (c[0], 100 * sum(d.histogram()[255:]) / (a.width * a.height)), fill=(255, 255, 255))
        bright = sum(k * n for k, n in enumerate(a.convert("L").histogram())) / (a.width * a.height)
        if bright < 12: print("DARK", c[0], round(bright, 1))
        s.save("%s/%02d_%s.jpg" % (out, i, c[0].replace(" ", "_").replace(",", "_").replace("(", "").replace(")", "")), quality=88)
        g = S + "_view%d_var3.png" % i          # the same place with the fog of war: what shines through it?
        if os.path.exists(g):
            g = Image.open(g).convert("RGB"); lit = sum(g.convert("L").histogram()[24:]) / (g.width * g.height); g.save("%s/%02d_fog.jpg" % (out, i), quality=85); print("with fog", c[0], "pixels brighter than 24: %.2f %%" % (100 * lit))
    print("pictures in", out)
