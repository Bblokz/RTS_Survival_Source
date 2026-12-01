"""Top-down plot of probe.json (outside Unreal, PIL). Up = +X (north), right = +Y (east). 4 px per m."""
import json
import sys

from PIL import Image, ImageDraw

C = (4300.0, 35000.0)
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/cemetery/"
R = 125
S = 4


def px(x, y):
    """rel metres -> pixel."""
    return (int((y + R) * S), int((R - x) * S))


def main(extra=None):
    r = json.load(open(OUT + "probe.json"))
    img = Image.new("RGB", (2 * R * S, 2 * R * S), (255, 255, 255))
    d = ImageDraw.Draw(img)
    H = r["heights_10m"]
    vals = [v for row in H for v in row if v is not None]
    lo, hi = min(vals), max(vals)
    for i, row in enumerate(H):
        for j, v in enumerate(row):
            if v is None:
                continue
            g = int(120 + 120 * (v - lo) / max(1, hi - lo))
            x, y = (i - 12) * 10, (j - 12) * 10
            a, b = px(x + 5, y - 5), px(x - 5, y + 5)
            d.rectangle([a, b], fill=(g, g, g))
            d.text(px(x, y - 4), str(round(v)), fill=(0, 0, 160))
    for k in range(-R, R + 1, 10):
        d.line([px(k, -R), px(k, R)], fill=(200, 200, 230) if k else (0, 0, 255))
        d.line([px(-R, k), px(R, k)], fill=(200, 200, 230) if k else (0, 0, 255))
    for e in r["actors"]:
        x, y = (e["x"] - C[0]) / 100, (e["y"] - C[1]) / 100
        if "spline" in e:
            pts = [px((p[0] - C[0]) / 100, (p[1] - C[1]) / 100) for p in e["spline"]]
            d.line(pts, fill=(0, 0, 255), width=3)
            continue
        if abs(x) > R or abs(y) > R:
            continue
        cls, lab = e["cls"], e["label"]
        if cls == "DecalActor":
            if any(k in lab for k in ("rut", "lane", "tracks", "manhole")):
                col, s = (255, 160, 0), 2
            else:
                continue
        elif "Ruin" in cls:
            col, s = (220, 0, 0), 0
        elif "Cover" in cls:
            col, s = (140, 70, 0), 0
        elif "Furn" in cls:
            col, s = (0, 150, 0), 2
        elif "Fence" in cls or "Barrier" in cls:
            col, s = (0, 0, 0), 0
        elif "Pole" in cls:
            col, s = (150, 0, 150), 3
        elif "Resource" in cls:
            col, s = (0, 200, 220), 5
        else:
            col, s = (255, 0, 255), 3
        if s == 0:
            ex, ey = min(e["ext"][0], 3000) / 100, min(e["ext"][1], 3000) / 100
            d.rectangle([px(x + ex, y - ey), px(x - ex, y + ey)], outline=col, width=2)
            d.text(px(x, y), lab[:16], fill=col)
        else:
            a = px(x, y)
            d.ellipse([a[0] - s, a[1] - s, a[0] + s, a[1] + s], fill=col)
            if col == (255, 0, 255):
                d.text((a[0] + 4, a[1]), lab[:22], fill=col)
    a, b = px(43, -43), px(-43, 43)
    d.ellipse([a, b], outline=(0, 120, 0), width=2)
    if extra:
        extra(d, px)
    img.save(OUT + "site_plot.png")


if __name__ == "__main__":
    main()
