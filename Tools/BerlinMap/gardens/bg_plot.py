"""overview plot of Ger_Berlin from the dump: ruins, heaps, lanes, mission / POI actors. x right, y down (UE top view)."""
import json
import math
import sys

from PIL import Image, ImageDraw, ImageFont

import bg_world as B

S = 0.03          # px per cm
X0, Y0, X1, Y1 = -27000.0, -51000.0, 27000.0, 51000.0


def px(x, y):
    return ((x - X0) * S, (y - Y0) * S)


def main(plan=None, out="overview"):
    W = B.World()
    im = Image.new("RGB", (int((X1 - X0) * S), int((Y1 - Y0) * S)), (236, 232, 224))
    d = ImageDraw.Draw(im)
    try:
        font = ImageFont.truetype("arial.ttf", 11)
    except Exception:
        font = ImageFont.load_default()
    for p in W.lanes:
        col = {"river": (150, 190, 220), "rail": (150, 130, 110), "track": (215, 205, 180)}.get(p["kind"], (200, 196, 186))
        pts = [px(*q) for q in p["points"]]
        d.line(pts, fill=col, width=max(1, int(p["width"] * S)), joint="curve")
    for f in W.features:
        x, y = px(*f["points"][0])
        r = (f.get("radius") or 300.0) * S
        d.ellipse([x - r, y - r, x + r, y + r], outline=(200, 120, 40))
        d.text((x + 3, y - 5), f["id"], fill=(170, 90, 20), font=font)
    for a in W.acts:
        if "x" not in a or a["cls"] == "DecalActor" or a["cls"].startswith("BP_BerlinRuin_"):
            continue
        fol = a.get("folder", "")
        if "be" not in a or max(a["be"][0], a["be"][1]) > 6000:
            continue
        bx, by = a["bo"][0], a["bo"][1]
        ex, ey = max(a["be"][0], 30), max(a["be"][1], 30)
        if fol.startswith("Mission") or "POI" in fol or a["cls"].startswith(("Rus_", "Enemy", "BP_Solo", "Resource_", "Ger_")):
            col = (220, 60, 60)
        elif "Heap" in a["cls"] or "Cover" in a["cls"]:
            col = (150, 140, 120)
        elif "Tree" in a["cls"] or "Willow" in a["cls"]:
            col = (60, 150, 60)
        elif a["cls"] in ("NiagaraActor", "AmbientSound", "Note", "PointLight"):
            continue
        else:
            col = (120, 120, 170)
        x0, y0 = px(bx - ex, by - ey)
        x1, y1 = px(bx + ex, by + ey)
        d.rectangle([x0, y0, x1, y1], outline=col)
    for r in W.ruins:
        col = (40, 40, 40) if r["piece"][0] == "B" else (20, 60, 150)
        pts = [px(*q) for q in B.rect_pts(r["cx"], r["cy"], r["hx"], r["hy"], r["yaw"])]
        d.polygon(pts, outline=col, fill=(200, 205, 225) if r["piece"][0] == "E" else None)
        # front tick (local +x)
        ca, sa = math.cos(math.radians(r["yaw"])), math.sin(math.radians(r["yaw"]))
        d.line([px(r["cx"], r["cy"]), px(r["cx"] + ca * (r["hx"] + 150), r["cy"] + sa * (r["hx"] + 150))], fill=(200, 0, 0))
        d.text(px(r["cx"] - 150, r["cy"] - 60), r["label"].split("_")[-1], fill=(0, 0, 0), font=font)
    if plan:
        for g in plan.get("gardens", []):
            d.polygon([px(*q) for q in g["ring"]], outline=(0, 160, 0), width=3)
            d.text(px(*g["ring"][0]), g["id"], fill=(0, 120, 0), font=font)
            for q in g.get("removed_boxes", []):
                d.polygon([px(*p) for p in q], outline=(255, 0, 255), width=2)
        for e in plan.get("foot_decals", []):
            ya = math.radians(e["yaw"])
            ru, rv = math.cos(ya), math.sin(ya)
            c = [(e["x"] + ru * e["su"] * fu - rv * e["sv"] * fv, e["y"] + rv * e["su"] * fu + ru * e["sv"] * fv)
                 for fu, fv in ((.5, .5), (.5, -.5), (-.5, -.5), (-.5, .5))]
            d.polygon([px(*q) for q in c], outline={"slab": (230, 140, 0), "trace": (0, 170, 200)}.get(e["key"], (200, 200, 0)))
    n = 3
    h = im.size[1] // n
    for k in range(n):
        im.crop((0, k * h, im.size[0], (k + 1) * h)).save(B.HERE + "%s_%d.png" % (out, k))
    im.save(B.HERE + out + ".png")
    print(im.size)


if __name__ == "__main__":
    plan = json.load(open(B.HERE + sys.argv[1])) if len(sys.argv) > 1 else None
    main(plan, sys.argv[2] if len(sys.argv) > 2 else "overview")


def zooms(plan_file="plan.json", out="zoom"):
    """one tile per garden: 80 x 80 m at 8 px / m, with everything that gets removed in magenta."""
    global S, X0, Y0, X1, Y1
    plan = json.load(open(B.HERE + plan_file))
    W = B.World()
    lab = {a["label"]: a for a in W.acts}
    tiles = []
    for g in plan["gardens"]:
        cx = sum(p[0] for p in g["ring"]) / 4.0
        cy = sum(p[1] for p in g["ring"]) / 4.0
        S = 0.08
        X0, Y0, X1, Y1 = cx - 4000, cy - 4000, cx + 4000, cy + 4000
        im = Image.new("RGB", (640, 640), (236, 232, 224))
        d = ImageDraw.Draw(im)
        for p in W.lanes:
            d.line([px(*q) for q in p["points"]], fill=(205, 200, 190), width=max(1, int(p["width"] * S)))
        for a in W.acts:
            if "x" not in a or abs(a["x"] - cx) > 5000 or abs(a["y"] - cy) > 5000:
                continue
            if a["cls"] == "DecalActor":
                if a["label"] in g["remove_actors"]:
                    x, y = px(a["x"], a["y"])
                    d.ellipse([x - 4, y - 4, x + 4, y + 4], outline=(255, 0, 255))
                continue
            if a["cls"].startswith("BP_BerlinRuin_") or "be" not in a or max(a["be"][:2]) > 5000:
                continue
            for comp in a.get("inst", []):
                for it in comp["items"]:
                    x, y = px(it[0], it[1])
                    d.point((x, y), fill=(120, 110, 100))
            if "inst" in a:
                continue
            col = (255, 0, 255) if a["label"] in g["remove_actors"] else (60, 150, 60) if "Dead" in a["cls"] else \
                (150, 140, 120) if "Heap" in a["cls"] else (90, 90, 190)
            x0, y0 = px(a["bo"][0] - max(a["be"][0], 20), a["bo"][1] - max(a["be"][1], 20))
            x1, y1 = px(a["bo"][0] + max(a["be"][0], 20), a["bo"][1] + max(a["be"][1], 20))
            d.rectangle([x0, y0, x1, y1], outline=col)
            d.text((x0, y0 - 10), a["cls"].replace("BP_Berlin", "")[:14], fill=col)
        for r in W.ruins:
            if abs(r["cx"] - cx) > 6000 or abs(r["cy"] - cy) > 6000:
                continue
            col = (255, 0, 255) if r["label"] in g["victims"] else (200, 0, 0) if r["label"] == g["host"] else (30, 30, 30)
            d.polygon([px(*q) for q in B.rect_pts(r["cx"], r["cy"], r["hx"], r["hy"], r["yaw"])], outline=col)
            ca, sa = math.cos(math.radians(r["yaw"])), math.sin(math.radians(r["yaw"]))
            d.line([px(r["cx"], r["cy"]), px(r["cx"] + ca * (r["hx"] + 150), r["cy"] + sa * (r["hx"] + 150))], fill=col)
            d.text(px(r["cx"] - 200, r["cy"]), r["label"][5:], fill=col)
        for it in g["remove_instances"]:
            x, y = px(it["x"], it["y"])
            d.rectangle([x - 3, y - 3, x + 3, y + 3], outline=(255, 0, 255))
        for p in g["pieces"]:
            L = 30 if "Pier" in p["bp"] else 400 if "Long" in p["bp"] else 200
            ca, sa = math.cos(math.radians(p["yaw"])), math.sin(math.radians(p["yaw"]))
            d.line([px(p["x"] - ca * L, p["y"] - sa * L), px(p["x"] + ca * L, p["y"] + sa * L)],
                   fill=(0, 110, 0) if "Low" in p["bp"] else (0, 60, 0), width=4)
        for f in g["fences"]:
            d.line([px(*q) for q in f], fill=(200, 120, 0), width=2)
            for q in f:
                x, y = px(*q)
                d.ellipse([x - 2, y - 2, x + 2, y + 2], fill=(200, 120, 0))
        for p in g["props"]:
            x, y = px(p["x"], p["y"])
            d.ellipse([x - 6, y - 6, x + 6, y + 6], outline=(0, 160, 0) if p["kind"] == "tree" else (120, 60, 0), width=2)
        for e in plan.get("foot_decals", []):
            if abs(e["x"] - cx) > 6000 or abs(e["y"] - cy) > 6000:
                continue
            ya = math.radians(e["yaw"])
            ru, rv = math.cos(ya), math.sin(ya)
            c = [(e["x"] + ru * e["su"] * fu - rv * e["sv"] * fv, e["y"] + rv * e["su"] * fu + ru * e["sv"] * fv)
                 for fu, fv in ((.5, .5), (.5, -.5), (-.5, -.5), (-.5, .5))]
            d.polygon([px(*q) for q in c], outline={"slab": (230, 140, 0), "trace": (0, 170, 200)}.get(e["key"], (190, 190, 0)))
        d.text((6, 6), "%s %s host %s  (%d, %d)" % (g["id"], g["kind"], g["host"][5:], cx, cy), fill=(0, 0, 0))
        tiles.append(im)
    cols = 2
    for s in range(0, len(tiles), 4):
        part = tiles[s:s + 4]
        sheet = Image.new("RGB", (cols * 640, ((len(part) + 1) // 2) * 640), (255, 255, 255))
        for i, t in enumerate(part):
            sheet.paste(t, ((i % cols) * 640, (i // cols) * 640))
        sheet.save(B.HERE + "%s_%d.png" % (out, s // 4))
    print(len(tiles), "tiles")
