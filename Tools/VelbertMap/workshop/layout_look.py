"""Plan picture of the yard: footprints, lane, drives. python layout_look.py -> pics/plan.jpg"""
import math

from PIL import Image, ImageDraw

import workshop_layout as L
from plan import KEEP_FREE

S, X0, Y0, X1, Y1 = .085, -13800, -38800, -3200, -22600
im = Image.new("RGB", (int((Y1 - Y0) * S), int((X1 - X0) * S)), (70, 66, 60))
d = ImageDraw.Draw(im)


def p(x, y):
    return (y - Y0) * S, (X1 - x) * S


def rect(x, y, hx, hy, yaw, c, name=""):
    a = math.radians(yaw)
    d.polygon([p(x + u * hx * math.cos(a) - v * hy * math.sin(a), y + u * hx * math.sin(a) + v * hy * math.cos(a)) for u, v in ((1, 1), (1, -1), (-1, -1), (-1, 1))], outline=c)
    d.text(p(x, y), name, fill=c)


for n, a, b, c, e in KEEP_FREE:
    d.rectangle([*p(b, c), *p(a, e)], fill=(88, 82, 74))
for k, m in L.MILLS.items():
    rect(m[0], m[1], m[2] / 2, m[3] / 2, 0, (255, 210, 120), "mill %d" % k)
rect(*L.CHIMNEY, 225, 225, 0, (255, 160, 90), "chimney"), rect(*L.SHED, 550, 1150, 0, (255, 210, 120), "shed")
SIZE = dict(Engine=(190, 370), Bench=(130, 150), Wheels=(170, 140), Scrap=(280, 330), Barrels=(240, 420), Tracks=(270, 350), Coal=(260, 230))
for n, x, y, yaw in L.YARD_PROPS:
    rect(x, y, *SIZE[n], yaw, (150, 220, 255), n)
for path, x, y, yaw in L.KIT_PROPS:
    rect(x, y, 32, 32, yaw, (150, 255, 180))
for n, x, y, yaw, h in L.YARD_DECALS:
    d.ellipse([*p(x + h, y - h), *p(x - h, y + h)], outline=(110, 100, 92))
for n, v in L.drives().items():
    x, y, _z = v["to_column"][0]
    rect(x, y, 330, 180, v["yaw"], (255, 120, 120), n)
    d.line([p(q[0], q[1]) for q in v["to_column"]], fill=(255, 120, 120), width=2), d.line([p(q[0], q[1]) for q in v["out"]], fill=(120, 255, 120), width=1)
    x, y, _z = v["to_column"][-1]
    rect(x, y, 330, 180, 90, (120, 255, 120))
rect(L.STAYS[2][0], L.STAYS[2][1], 330, 190, L.STAYS[2][2], (200, 120, 255), "hull stays")
for n, x, y, r in (("hoist (living)", -6400, -33600, 160), ("test engine (living)", -6150, -28700, 160)):
    d.ellipse([*p(x + r, y - r), *p(x - r, y + r)], outline=(255, 255, 0)), d.text(p(x, y), n, fill=(255, 255, 0))
rect(-5500, -25200, 200, 1200, 0, (90, 160, 255), "race")
im.save("V:/RR_Velbert/workshop/pics/plan.jpg", quality=92)
print(im.size)
