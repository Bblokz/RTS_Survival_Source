"""Draw and sum up gh_battle_test.py results on the SK_Greenhouse plan.

    python gh_battle_report.py <tag> [<tag> ...]
Writes Saved/SkirmishMaps/Greenhouse/battle/report_<tags>/: one panel per scenario (west force blue, east force red,
thin = track, dot = hit taken, X = death, yellow square = jam), a sheet of all panels, a heat map of every hit and
every jam over all scenarios, and summary.txt (per corridor and per side; west vs east fairness on swapped runs).
"""
import json
import math
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gh_terrain_gen as T  # noqa: E402  (constants only)

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/"
PLAN = ROOT + "terrain/preview.png"
COL = {"west": (60, 140, 255), "east": (255, 70, 60)}


def px(x, y, k=1.0):
    return ((y + T.SIZE / 2.0) / T.QUAD_CM * 2.0 * k, (T.SIZE / 2.0 - x) / T.QUAD_CM * 2.0 * k)


def crop_box(img):
    a = px(T.HALF, -T.HALF)
    b = px(-T.HALF, T.HALF)
    return (int(a[0]), int(a[1]), int(b[0]), int(b[1]))


def panel(r, base):
    img = base.copy()
    d = ImageDraw.Draw(img)
    for un in r["units"]:
        c = COL[un["side"]]
        pts = [px(p[1], p[2]) for p in un["track"]]
        if len(pts) > 1:
            d.line(pts, fill=c, width=3 if un["cls"] != "infantry" else 2)
        for h in un["hits"]:
            x, y = px(h[1], h[2])
            d.ellipse([x - 4, y - 4, x + 4, y + 4], fill=c)
        if un["dead_at"] is not None and un.get("dead_xy"):
            x, y = px(*un["dead_xy"])
            d.line([x - 9, y - 9, x + 9, y + 9], fill=(255, 255, 255), width=4)
            d.line([x - 9, y + 9, x + 9, y - 9], fill=(255, 255, 255), width=4)
        for j in un["jams"]:
            x, y = px(j["x"], j["y"])
            d.rectangle([x - 8, y - 8, x + 8, y + 8], outline=(255, 230, 40), width=4)
    if r.get("contact"):
        x, y = px(r["contact"]["x"], r["contact"]["y"])
        d.ellipse([x - 16, y - 16, x + 16, y + 16], outline=(255, 255, 255), width=4)
    img = img.crop(crop_box(img))
    w_, e_ = r["sides"]["west"], r["sides"]["east"]
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, img.size[0], 44], fill=(15, 15, 15))
    d.text((8, 4), "%s  %ss  winner %s" % (r["name"], r["game_s"], r["winner"]), fill=(255, 255, 255))
    d.text((8, 24), "west %s %d/%d hp %.2f jams %d | east %s %d/%d hp %.2f jams %d" % (
        w_["fac"], w_["alive"], w_["units"], w_["hp_left"] or 0, w_["jams"],
        e_["fac"], e_["alive"], e_["units"], e_["hp_left"] or 0, e_["jams"]), fill=(255, 255, 255))
    return img


def main(tags):
    res = []
    for t in tags:
        res += [r for r in json.load(open(ROOT + "battle/battle_%s.json" % t)) if "units" in r]
    out = ROOT + "battle/report_%s/" % "_".join(tags)
    os.makedirs(out, exist_ok=True)
    base = Image.open(PLAN).convert("RGB")
    panels = []
    for r in res:
        p = panel(r, base)
        p.save(out + r["name"] + ".png")
        panels.append(p.resize((p.size[0] // 2, p.size[1] // 2)))
    if panels:
        cols = 3
        w, h = panels[0].size
        sheet = Image.new("RGB", (w * cols, h * ((len(panels) + cols - 1) // cols)), (0, 0, 0))
        for k, p in enumerate(panels):
            sheet.paste(p, ((k % cols) * w, (k // cols) * h))
        sheet.save(out + "sheet.png")
    # heat: every hit (orange) and jam (yellow box) and death (white X) of every scenario
    img = base.copy()
    d = ImageDraw.Draw(img)
    for r in res:
        for un in r["units"]:
            for h in un["hits"]:
                x, y = px(h[1], h[2])
                d.ellipse([x - 3, y - 3, x + 3, y + 3], fill=(255, 140, 0))
            for j in un["jams"]:
                x, y = px(j["x"], j["y"])
                d.rectangle([x - 7, y - 7, x + 7, y + 7], outline=(255, 230, 40), width=3)
            if un["dead_at"] is not None and un.get("dead_xy"):
                x, y = px(*un["dead_xy"])
                d.line([x - 7, y - 7, x + 7, y + 7], fill=(255, 255, 255), width=3)
                d.line([x - 7, y + 7, x + 7, y - 7], fill=(255, 255, 255), width=3)
    img.crop(crop_box(img)).save(out + "heat.png")
    # summary
    lines = []
    for r in res:
        c = r.get("contact") or {}
        lines.append("%-24s %5.0fs contact %s at (%s, %s) | west %s %d/%d %.2f | east %s %d/%d %.2f | %s | jams w%d e%d" % (
            r["name"], r["game_s"], c.get("t"), c.get("x"), c.get("y"),
            r["sides"]["west"]["fac"], r["sides"]["west"]["alive"], r["sides"]["west"]["units"], r["sides"]["west"]["hp_left"] or 0,
            r["sides"]["east"]["fac"], r["sides"]["east"]["alive"], r["sides"]["east"]["units"], r["sides"]["east"]["hp_left"] or 0,
            r["winner"], r["sides"]["west"]["jams"], r["sides"]["east"]["jams"]))
    lines.append("")
    # fairness: per corridor + formation, how the west side did in normal vs swapped runs
    by = {}
    for r in res:
        key = r["name"].replace("_swap", "")
        by.setdefault(key, {})["swap" if r["name"].endswith("_swap") else "norm"] = r
    lines.append("fairness (hp left west - east; same factions, sides swapped):")
    for k, v in sorted(by.items()):
        if len(v) < 2:
            continue
        def ger_minus_rus(r):
            g = [s for s in r["sides"].values() if s["fac"] == "ger"][0]["hp_left"] or 0
            u_ = [s for s in r["sides"].values() if s["fac"] == "rus"][0]["hp_left"] or 0
            return g - u_
        a, b = ger_minus_rus(v["norm"]), ger_minus_rus(v["swap"])
        lines.append("  %-18s ger-rus with ger west %+.2f, with ger east %+.2f -> west side worth %+.2f" % (k, a, b, (a - b) / 2.0))
    # mirror runs (same faction both sides): the map alone decides, so west - east is the west start's worth
    mirror = [r for r in res if r["sides"]["west"]["fac"] == r["sides"]["east"]["fac"]]
    if mirror:
        lines.append("")
        lines.append("mirror runs (same faction both sides; hp left west - east = what the west start is worth):")
        total = 0.0
        for r in mirror:
            dv = (r["sides"]["west"]["hp_left"] or 0) - (r["sides"]["east"]["hp_left"] or 0)
            total += dv
            lines.append("  %-28s %+.2f" % (r["name"], dv))
        lines.append("  %-28s %+.2f over %d runs" % ("mean", total / len(mirror), len(mirror)))
    lines.append("")
    lines.append("jams (outside combat):")
    for r in res:
        for un in r["units"]:
            for j in un["jams"]:
                lines.append("  %-24s %s %s %-8s t=%s..%s (%d, %d) near %s" % (
                    r["name"], un["side"], un["fac"], un["cls"], j["t"], j["end"], j["x"], j["y"], j["near"][:6]))
    open(out + "summary.txt", "w").write("\n".join(lines))
    print("\n".join(lines))
    print("wrote", out)


if __name__ == "__main__":
    main(sys.argv[1:])
