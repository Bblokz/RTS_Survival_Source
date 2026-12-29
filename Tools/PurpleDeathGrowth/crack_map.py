"""Draws T_PD_Bulge_L_Crack: where light comes out of the broken ground of a tusk (SM_PD_Bulge_L), seen from above on the closed dome, 5.12 m wide, X right, Unreal's Y down.
The five long cracks are the seams between the flaps of skin (same random numbers as bulge() in generate_spines.py); they run on, thinner, through the ring into the strands,
with short branches and pieces of the gap round the dome.   python crack_map.py <out.png>"""
import math
import sys
import numpy as np
from PIL import Image, ImageFilter

SIZE, WIDE, OVER = 512, 5.12, 2          # pixels, metres, drawn at twice the size
SEED, COUNT, HINGE = 67, 5, 1.02
r = np.random.default_rng(SEED)
turn = r.uniform(0, 360)
share = r.uniform(.75, 1.25, COUNT)
seams = turn + np.concatenate([[0], np.cumsum(share)])[:-1] / share.sum() * 360
r = np.random.default_rng(11)          # the drawing's own chance
n = SIZE * OVER
yy, xx = np.mgrid[0:n, 0:n]
X, Y = (xx + .5) / n * WIDE - WIDE / 2, -((yy + .5) / n * WIDE - WIDE / 2)          # Blender's Y is minus Unreal's
light = np.zeros((n, n))


def line(points, widths, power=1.0):
    """A crack: full light inside its width, a soft edge as wide again."""
    global light
    for (a, b, wa, wb) in zip(points[:-1], points[1:], widths[:-1], widths[1:]):
        e = b - a
        t = np.clip(((X - a[0]) * e[0] + (Y - a[1]) * e[1]) / max(e @ e, 1e-9), 0, 1)
        d, w = np.hypot(X - a[0] - e[0] * t, Y - a[1] - e[1] * t), wa + (wb - wa) * t
        light = np.maximum(light, power * np.clip(1.5 - d / w, 0, 1) ** 1.5)


def polar(radius, degrees):
    return np.array([radius * math.cos(math.radians(degrees)), radius * math.sin(math.radians(degrees))])


paths = []
for k, a in enumerate(seams):
    force = (1.05, .5, .8, .42, .7)[k]
    radii = np.concatenate([np.linspace(.04, 1.02, 9), np.linspace(1.16, r.uniform(1.55, 2.0), 5)])
    bend = np.cumsum(r.uniform(-1, 1, len(radii)) * np.where(radii > 1.1, 6, 1))
    side = r.uniform(-.045, .045, len(radii)) * (radii > .1)          # broken, not drawn with a ruler
    path = [polar(q, a + b * .6) + polar(s, a + 90) for q, b, s in zip(radii, bend, side)]
    paths.append(path)
    line(path, force * np.interp(radii, [0, .3, .8, 1.05, 2.0], [.028, .050, .064, .050, .007]))
    for m in r.choice(np.arange(2, 11), 4, replace=False):          # branches
        way = a + r.choice([-1, 1]) * r.uniform(35, 70)
        reach = r.uniform(.22, .5)
        q = [path[m], path[m] + polar(reach * .5, way + r.uniform(-14, 14)), path[m] + polar(reach, way + r.uniform(-25, 25))]
        line(q, [.024, .016, .004], .75)
for k, (at, to) in enumerate(((3, 4), (6, 5), (4, 6), (5, 3), (7, 7))):          # cracks across a flap, from seam to seam
    a, b = paths[k][at], paths[(k + 1) % COUNT][to]
    e = b - a
    q = [a + e * s + np.array([-e[1], e[0]]) * r.uniform(-.13, .13) * (0 < s < 1) - polar(-.10, seams[k] + 36) * (0 < s < 1) for s in (0, .22, .45, .7, 1)]
    if k in (1, 4):          # two of them end halfway
        q = q[:4]
    line(q, np.linspace(.030, .006 if k in (1, 4) else .020, len(q)), .75)
a = 0.0
while a < 360:          # the gap round the dome, in pieces
    long = r.uniform(18, 42)
    steps = np.arange(0, long + 1, 6)
    line([polar(1.06 + r.uniform(-.035, .035), a + s) for s in steps], np.interp(steps / long, [0, .5, 1], [.005, .026, .005]), .7)
    a += long + r.uniform(8, 26)
out = light.reshape(SIZE, OVER, SIZE, OVER).mean((1, 3))


def cloud(cell, chance):
    grid = Image.fromarray(np.random.default_rng(chance).random((SIZE // cell + 2,) * 2).astype(np.float32))
    return np.clip(np.asarray(grid.resize((SIZE, SIZE), Image.BICUBIC)), 0, 1)


uneven = np.clip(.12 + 1.35 * (.6 * cloud(46, 3) + .4 * cloud(15, 4)) ** 1.3, 0, 1)          # strong here, nearly out there: no star, no net
soft = np.asarray(Image.fromarray((out * uneven * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(7))).astype(float) / 255
out = np.maximum(out * uneven, soft * .55)          # the skin beside a crack lets a little of it through
out[[0, -1]] = 0; out[:, [0, -1]] = 0
Image.fromarray((out * 255).astype(np.uint8), "L").save(sys.argv[1])
print("seams", [round(q % 360) for q in seams], "lit share %.3f" % (out > .5).mean())
