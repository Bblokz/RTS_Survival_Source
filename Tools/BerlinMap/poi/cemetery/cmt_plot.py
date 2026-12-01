"""Plan of the cemetery layout over the site plot (outside Unreal, PIL): Saved/BerlinPOI/cemetery/layout_plot.png."""
import importlib
import math
import sys

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/cemetery")
import cmt_layout as Lay  # noqa: E402
import cmt_plot_site as site  # noqa: E402

importlib.reload(Lay)
COL = {"01_HeadstoneRow": (90, 90, 200), "02_HeadstonePair": (60, 130, 220), "03_FamilyStele": (0, 170, 170),
       "04_WalledPlot": (200, 120, 0), "05_ToppledStones": (120, 90, 40), "06_Obelisk": (200, 0, 200),
       "07_MausoleumGable": (180, 0, 0), "08_MausoleumFlat": (180, 0, 0), "09_MausoleumRuin": (140, 40, 40),
       "10_Chapel": (120, 0, 0)}


def draw(d, px):
    m = lambda v: v / 100.0  # noqa: E731
    for side, (p0, p1) in Lay.SIDES.items():
        d.line([px(m(p0[0]), m(p0[1])), px(m(p1[0]), m(p1[1]))], fill=(110, 60, 30), width=4)
    for side, kind, (cx, cy), w in Lay.openings_world():
        col = {"gate": (0, 200, 0), "breach": (255, 0, 0), "infantry": (255, 200, 0)}[kind]
        if side in ("N", "S"):
            a, b = px(m(cx), m(cy - w / 2)), px(m(cx), m(cy + w / 2))
        else:
            a, b = px(m(cx - w / 2), m(cy)), px(m(cx + w / 2), m(cy))
        d.line([a, b], fill=col, width=7)
    for c, rad, _ in Lay.CRATERS:
        a, b = px(m(c[0] + rad), m(c[1] - rad)), px(m(c[0] - rad), m(c[1] + rad))
        d.ellipse([a, b], outline=(90, 60, 30), width=2)
    items = [("10_Chapel", Lay.CHAPEL[0], Lay.CHAPEL[1]), ("06_Obelisk", Lay.OBELISK[0], 0.0)] + Lay.MAUSOLEUMS + \
        Lay.PLOTS + [("03_FamilyStele", c, y) for c, y in Lay.STELES] + Lay.fields() + Lay.toppled()
    for piece, c, yaw in items:
        hx, hy = Lay.HALF[piece]
        a = math.radians(yaw)
        pts = []
        for sx, sy in ((1, 1), (1, -1), (-1, -1), (-1, 1)):
            lx, ly = sx * hx, sy * hy
            pts.append(px(m(c[0] + lx * math.cos(a) - ly * math.sin(a)), m(c[1] + lx * math.sin(a) + ly * math.cos(a))))
        d.polygon(pts, outline=COL[piece])
        fx, fy = c[0] + math.cos(a) * hx, c[1] + math.sin(a) * hx
        d.line([px(m(c[0]), m(c[1])), px(m(fx), m(fy))], fill=COL[piece], width=1)
    for pid, (x, y, yaw), _ in Lay.POSTS:
        q = px(m(x), m(y))
        d.ellipse([q[0] - 6, q[1] - 6, q[0] + 6, q[1] + 6], fill=(255, 0, 0))
        d.text((q[0] + 8, q[1] - 6), pid, fill=(255, 0, 0))
    d.text((10, 10), "fields: %d rows, toppled %d" % (len(Lay.fields()), len(Lay.toppled())), fill=(0, 0, 0))


if __name__ == "__main__":
    site.OUT_NAME = "layout_plot.png"
    import PIL.Image  # noqa: F401
    orig_save = None
    site.main(extra=draw)
    import shutil
    shutil.copy(site.OUT + "site_plot.png", site.OUT + "layout_plot.png")
    print(len(Lay.fields()), "rows")
