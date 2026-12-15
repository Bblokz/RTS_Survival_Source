"""SK_Greenhouse round 3b: trade traces for the two start halls, drawn here (numpy + PIL, no Unreal, no Blender).

    python gh_trade_decals.py     -> Saved/SkirmishMaps/Greenhouse/decals/T_GH_TradeDecal_BCO.png / _NRS.png
                                     + trade_sheet.png (the cells on a concrete-grey card, for a look)

Why: the start halls' floors stay free of pieces (the base is built there), and three readers of the pictures knew
the potting hall from its painted name only. What a hall was used for can still lie on its floor: rows of pots, soil
heaps, the barrow trail from the soil bays, sack and pallet prints. Flat, so nothing blocks a building or a unit.

Same contract as gh_glass_decals.py (instances of M_BerlinRubbleDecal): 4 x 4 cells, cell 0 top left, one cell =
400 cm on the ground at scale 1. The generator places these 2 to 3 times larger (size 900 to 1200), so a pot drawn
22 cm across lies 55 cm across on the floor: large enough to count from the game camera.

Cells (NAMES): 0 PotRows       pots standing in rows, seen from above, a few broken or gone (ring prints)
               1 PotsFallen    a row knocked over: halves, shards and their soil
               2 SoilHeap      a heap of potting soil with a barrow rut leaving it towards the top edge
               3 BarrowTrail   soil dribbled along two wheel ruts, left to right through the whole cell
               4 ShardField    terracotta shards and soil crumbs
               5 SackRows      peat sacks laid in a row, two torn open
               6 PalletRows    pallet prints side by side with what the crates left (straw, slats)
               7 StrawSpill    packing straw and broken slats
"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage

import gh_glass_decals as GD

OUT = GD.OUT
NAMES = ["PotRows", "PotsFallen", "SoilHeap", "BarrowTrail", "ShardField", "SackRows", "PalletRows", "StrawSpill", "FernBeds", "BedRows", "BedHex", "BedBorder", "BedHexPlain"]
N, CM, TAU, CELL = GD.N, GD.CM, GD.TAU, GD.CELL

SOIL = np.array((0.125, 0.085, 0.058))        # damp potting soil
SOIL_DRY = np.array((0.2, 0.15, 0.105))
TERRA = np.array((0.62, 0.27, 0.13))         # terracotta
TERRA_DK = np.array((0.36, 0.15, 0.08))
SACK = np.array((0.56, 0.5, 0.38))           # jute
WOOD = np.array((0.4, 0.31, 0.2))
STRAW = np.array((0.7, 0.58, 0.3))
RUT = np.array((0.06, 0.05, 0.04))


class Cell(GD.Cell):
    def finish(self):
        """GD.Cell.finish, with the NRS map shrunk channel by channel. Pillow shrinks an RGBA image with its colour
        premultiplied by alpha, and NRS keeps the glass-piece mask in alpha: on every bit of soil (piece 0) the normal
        and the roughness came out 0 - a steep, glossy floor that showed as "a black void with blue speckle" (read 47,
        3 of 3 readers, on the bed decals; the same on the soil heaps, the fern beds and the soot under the pot rows)."""
        sh = np.clip(ndimage.gaussian_filter(self.shadow, 1.2 * CM) - self.piece, 0, 1)
        m3 = (sh * 0.75)[..., None]
        self.col = self.col * (1 - m3) + np.array((0.05, 0.06, 0.055)) * m3
        self.a = np.maximum(self.a, sh * 0.42)
        border = np.minimum(np.minimum(self.x, 400 - self.x), np.minimum(self.y, 400 - self.y))
        self.a *= np.clip((border - 3.0) / 14.0, 0, 1)
        scale = np.minimum(1.0, 0.95 / np.maximum(np.hypot(self.nx, self.ny), 1e-6))
        nx, ny = self.nx * scale, self.ny * scale
        bco = np.dstack([self.col, self.a])
        nrs = np.dstack([nx * 0.5 + 0.5, -ny * 0.5 + 0.5, self.rough, self.piece])
        img = Image.fromarray((np.clip(bco, 0, 1) * 255.0 + 0.5).astype(np.uint8), "RGBA")
        out = [img.resize((CELL, CELL), Image.BOX)]
        chans = [Image.fromarray((np.clip(nrs[..., k], 0, 1) * 255.0 + 0.5).astype(np.uint8), "L").resize((CELL, CELL), Image.BOX)
                 for k in range(4)]
        out.append(Image.merge("RGBA", chans))
        return out

    def soft(self, img, blur_cm=0.5):
        return np.asarray(img.filter(ImageFilter.GaussianBlur(blur_cm * CM))) / 255.0

    def poly(self, pts, col, alpha=1.0, rough=0.8, piece=1.0, lift=2.0):
        img = Image.new("L", (N, N), 0)
        ImageDraw.Draw(img).polygon([(x * CM, y * CM) for x, y in pts], fill=255)
        m = self.soft(img, 0.25)
        if lift:
            self.shadow = np.maximum(self.shadow, ndimage.shift(m, (lift * CM, lift * 0.75 * CM), order=0))
        self.blend(m, np.array(col) * self.rng.uniform(0.86, 1.12), alpha, rough, piece)
        return m

    def soil(self, shape, alpha=0.95, dry=0.3):
        """Soil where `shape` (0..1) says: clumpy, darker in the middle, a dry pale rim."""
        clump = 0.55 + 0.75 * self.noise(6.0, 3)
        m = np.clip(shape * clump * 1.6, 0, 1)
        col = SOIL[None, None, :] * (1 - dry * (1 - m[..., None])) + SOIL_DRY[None, None, :] * dry * (1 - m[..., None])
        m3 = m[..., None]
        self.col = self.col * (1 - m3) + col * (0.8 + 0.4 * self.noise(2.0, 2)[..., None]) * m3
        self.rough = self.rough * (1 - m) + 0.96 * m
        self.a = np.maximum(self.a, alpha * m)
        g = self.noise(1.6, 2) - 0.5
        self.nx += m * np.gradient(g, axis=1) * 30.0
        self.ny += m * np.gradient(g, axis=0) * 30.0

    def pot(self, cx, cy, r, state="whole"):
        """A pot from above: rim ring, soil inside. state: whole / empty / print (only the ring it left) / broken."""
        d = np.hypot(self.x - cx, self.y - cy)
        outer = np.clip((r - d) * CM / 1.5, 0, 1)
        inner = np.clip((r * 0.76 - d) * CM / 1.5, 0, 1)
        rim = np.clip(outer - inner, 0, 1)
        rng = self.rng
        if state == "print":
            ring = np.clip(outer - np.clip((r * 0.86 - d) * CM / 1.5, 0, 1), 0, 1)
            self.blend(ring * 0.7, SOIL_DRY * 0.8, 0.8, 0.9)
            return
        tone = TERRA * rng.uniform(0.8, 1.15) + (TERRA_DK - TERRA) * rng.uniform(0.0, 0.35)
        if state == "broken":
            a0 = rng.uniform(0, TAU)
            wedge = ((np.arctan2(self.y - cy, self.x - cx) - a0) % TAU) < rng.uniform(1.8, 3.4)
            outer, inner, rim = outer * wedge, inner * wedge, rim * wedge
            self.soil(self.blob(cx + math.cos(a0 + 4.2) * r * 0.9, cy + math.sin(a0 + 4.2) * r * 0.9, r * 1.5, 0.8), 0.9)
            for _ in range(rng.randint(3, 6)):
                self.shard_t(cx + math.cos(a0 + 4.2 + rng.uniform(-1, 1)) * r * rng.uniform(0.6, 2.0),
                             cy + math.sin(a0 + 4.2 + rng.uniform(-1, 1)) * r * rng.uniform(0.6, 2.0), r * rng.uniform(0.25, 0.5))
        self.shadow = np.maximum(self.shadow, ndimage.shift(outer, (4.0 * CM, 3.0 * CM), order=0))
        if state == "empty":
            self.blend(inner, TERRA_DK * 0.55, 1.0, 0.85, 1.0)
        else:
            self.blend(inner, SOIL * rng.uniform(0.9, 1.5), 1.0, 0.95, 1.0)
        self.blend(rim, tone, 1.0, 0.62, 1.0)
        self.nx += rim * (self.x - cx) / (d + 1e-6) * 0.55
        self.ny += rim * (self.y - cy) / (d + 1e-6) * 0.55

    def shard_t(self, x, y, r):
        """One terracotta shard: a curved sliver or a three-cornered piece."""
        rng = self.rng
        a0, k = rng.uniform(0, TAU), rng.choice((3, 4, 5))
        pts = [(x + math.cos(a0 + TAU * i / k + rng.uniform(-0.3, 0.3)) * r * rng.uniform(0.55, 1.0),
                y + math.sin(a0 + TAU * i / k + rng.uniform(-0.3, 0.3)) * r * rng.uniform(0.55, 1.0)) for i in range(k)]
        m = self.poly(pts, TERRA * rng.uniform(0.75, 1.1) + (TERRA_DK - TERRA) * rng.uniform(0, 0.5), 1.0, 0.65, 1.0, 1.2)
        a = rng.uniform(0, TAU)
        self.nx = self.nx * (1 - m) + math.cos(a) * 0.3 * m
        self.ny = self.ny * (1 - m) + math.sin(a) * 0.3 * m

    def straw(self, shape, count):
        rng = self.rng
        img = Image.new("L", (N, N), 0)
        dr = ImageDraw.Draw(img)
        placed = tries = 0
        while placed < count and tries < count * 30:
            tries += 1
            x, y = rng.uniform(6, 394), rng.uniform(6, 394)
            if rng.random() > shape[int(y * CM), int(x * CM)]:
                continue
            a, ln = rng.uniform(0, TAU), rng.uniform(5, 16)
            dr.line([((x - math.cos(a) * ln) * CM, (y - math.sin(a) * ln) * CM), ((x + math.cos(a) * ln) * CM, (y + math.sin(a) * ln) * CM)],
                    fill=rng.randint(150, 255), width=max(1, int(0.7 * CM)))
            placed += 1
        m = np.asarray(img) / 255.0
        self.blend(m, STRAW, 0.95, 0.7, 1.0)

    def ruts(self, pts, gauge=26.0, width=3.2, alpha=0.75):
        """Two wheel ruts along the polyline pts (cm), `gauge` apart."""
        for sgn in (-1.0, 1.0):
            img = Image.new("L", (N, N), 0)
            dr = ImageDraw.Draw(img)
            side = []
            for i, (x, y) in enumerate(pts):
                a, b = pts[max(0, i - 1)], pts[min(len(pts) - 1, i + 1)]
                ln = math.hypot(b[0] - a[0], b[1] - a[1]) or 1.0
                side.append(((x - (b[1] - a[1]) / ln * gauge / 2 * sgn) * CM, (y + (b[0] - a[0]) / ln * gauge / 2 * sgn) * CM))
            dr.line(side, fill=255, width=max(1, int(width * CM)), joint="curve")
            m = self.soft(img, 0.5) * (0.55 + 0.6 * self.noise(7.0, 2))
            self.blend(np.clip(m, 0, 1), RUT, alpha, 0.9)


def cell_pot_rows(seed, fallen):
    c = Cell(seed)
    rng = c.rng
    c.soil(c.blob(200, 200, 215, 0.5) * (0.25 + 0.5 * c.noise(30.0)), 0.75, 0.6)
    r = 22.0
    for j in range(5):
        for i in range(6):
            cx, cy = 50 + i * 60 + rng.uniform(-4, 4), 62 + j * 69 + rng.uniform(-4, 4)
            t = rng.random()
            if fallen:
                state = "broken" if t < 0.5 else "print" if t < 0.7 else "empty" if t < 0.82 else "whole"
            else:
                state = "broken" if t < 0.1 else "print" if t < 0.2 else "empty" if t < 0.32 else "whole"
            c.pot(cx, cy, r * rng.uniform(0.86, 1.05), state)
    if fallen:
        for _ in range(60):
            c.shard_t(rng.uniform(30, 370), rng.uniform(30, 370), rng.uniform(4, 9))
    return c.finish()


def cell_soil_heap(seed):
    c = Cell(seed)
    rng = c.rng
    heap = np.clip(c.blob(200, 225, 150, 0.75) * (0.5 + 0.9 * c.noise(45.0)) + c.blob(150, 250, 80, 0.8) * 0.6, 0, 1)
    c.soil(np.clip(heap * 1.3, 0, 1), 0.97, 0.25)
    c.ruts([(205, 215), (212, 150), (200, 90), (205, 8)], alpha=0.85)
    c.soil(c.blob(205, 110, 60, 1.0) * 0.45, 0.8, 0.5)
    for _ in range(14):
        a, d = rng.uniform(0, TAU), rng.uniform(60, 165)
        c.shard_t(200 + math.cos(a) * d, 225 + math.sin(a) * d * 0.8, rng.uniform(4, 10))
    for x, y in ((120, 300), (285, 290), (250, 330)):
        c.pot(x, y, 20, "whole" if rng.random() < 0.6 else "broken")
    return c.finish()


def cell_barrow_trail(seed):
    c = Cell(seed)
    rng = c.rng
    pts = [(x, 200 + 9 * math.sin(x / 70.0 + 1.0)) for x in range(-10, 420, 20)]
    band = np.clip(1.0 - np.abs(c.y - (200 + 9 * np.sin(c.x / 70.0 + 1.0))) / 46.0, 0, 1)
    c.soil(band * (0.2 + 0.95 * c.noise(26.0)) * 0.95, 0.9, 0.45)
    c.ruts(pts, gauge=30.0, width=4.0, alpha=0.9)
    for _ in range(7):
        x = rng.uniform(20, 380)
        c.soil(c.blob(x, 200 + rng.uniform(-30, 30), rng.uniform(14, 30), 0.9), 0.95, 0.2)
    for _ in range(9):
        c.shard_t(rng.uniform(20, 380), 200 + rng.uniform(-55, 55), rng.uniform(3, 8))
    out = c.finish()
    return out


def cell_shards(seed):
    c = Cell(seed)
    rng = c.rng
    shape = np.clip(c.blob(200, 200, 190, 0.6) * (0.3 + 1.1 * c.noise(40.0)), 0, 1)
    c.soil(shape * 0.6, 0.85, 0.5)
    for _ in range(150):
        a, d = rng.uniform(0, TAU), abs(rng.gauss(0, 85))
        c.shard_t(200 + math.cos(a) * d, 200 + math.sin(a) * d, rng.uniform(4, 13))
    for x, y in ((170, 190), (240, 225)):
        c.pot(x, y, 22, "broken")
    return c.finish()


def cell_sacks(seed):
    c = Cell(seed)
    rng = c.rng
    c.soil(c.blob(200, 215, 200, 0.5) * (0.2 + 0.5 * c.noise(30.0)), 0.7, 0.6)
    for j in range(2):
        for i in range(4):
            cx, cy = 62 + i * 92 + rng.uniform(-5, 5), 130 + j * 135 + rng.uniform(-6, 6)
            a = rng.uniform(-0.12, 0.12)
            w, h = 39.0, 56.0
            ca, sa = math.cos(a), math.sin(a)
            pts = [(cx + px * ca - py * sa, cy + px * sa + py * ca) for px, py in ((-w, -h), (w, -h), (w, h), (-w, h))]
            torn = rng.random() < 0.3
            m = c.poly(pts, SACK, 1.0, 0.85, 1.0, 3.0)
            pil = c.noise(3.0, 2)                                       # pillow shading and the weave
            c.col = c.col * (1 - m[..., None]) + c.col * (0.82 + 0.3 * pil[..., None]) * m[..., None]
            d = np.hypot((c.x - cx) / w, (c.y - cy) / h)
            c.nx += m * (c.x - cx) / w * np.clip(d, 0, 1) * 0.5
            c.ny += m * (c.y - cy) / h * np.clip(d, 0, 1) * 0.5
            for k in (-1, 1):                                           # the two stitched ends
                e0 = (cx + (-w) * ca - k * (h - 6) * sa, cy + (-w) * sa + k * (h - 6) * ca)
                e1 = (cx + w * ca - k * (h - 6) * sa, cy + w * sa + k * (h - 6) * ca)
                c.line(e0, e1, 2.0, SACK * 0.55, 0.9, 0.9)
            if torn:
                c.soil(c.blob(cx + rng.uniform(-10, 10), cy + h * 0.9, 48, 0.8), 0.97, 0.2)
                c.soil(c.blob(cx, cy + h * 0.2, 22, 0.9), 0.97, 0.2)
    return c.finish()


def cell_pallets(seed):
    c = Cell(seed)
    rng = c.rng
    c.blend(c.blob(200, 200, 215, 0.4) * (0.2 + 0.4 * c.noise(30.0)), STRAW * 0.6, 0.45, 0.85)
    for j in range(2):
        for i in range(3):
            cx, cy = 75 + i * 125 + rng.uniform(-6, 6), 105 + j * 185 + rng.uniform(-6, 6)
            a = rng.uniform(-0.1, 0.1)
            ca, sa = math.cos(a), math.sin(a)
            gone = rng.random() < 0.2
            for k in range(6):                                          # six deck slats
                if gone and k in (1, 2, 4):
                    continue
                py = -62 + k * 25
                pts = [(cx + px * ca - (py + q) * sa, cy + px * sa + (py + q) * ca) for px, q in ((-52, -8), (52, -8), (52, 8), (-52, 8))]
                m = c.poly(pts, WOOD * rng.uniform(0.8, 1.15), 1.0, 0.82, 1.0, 2.5)
                c.col = c.col * (1 - m[..., None]) + c.col * (0.8 + 0.4 * c.noise(1.0, 1)[..., None]) * m[..., None]
            if not gone and rng.random() < 0.55:                        # a crate left on it
                s_ = rng.uniform(30, 40)
                ox, oy = rng.uniform(-10, 10), rng.uniform(-14, 14)
                pts = [(cx + ox + px * ca - py * sa, cy + oy + px * sa + py * ca) for px, py in ((-s_, -s_), (s_, -s_), (s_, s_), (-s_, s_))]
                c.poly(pts, WOOD * 1.25, 1.0, 0.75, 1.0, 6.0)
                c.line(pts[0], pts[2], 3.0, WOOD * 0.6, 0.95, 0.8)
                c.line(pts[1], pts[3], 3.0, WOOD * 0.6, 0.95, 0.8)
    c.straw(np.clip(c.blob(200, 200, 200, 0.6) * (0.2 + 0.8 * c.noise(30.0)), 0, 1) * 0.6, 260)
    return c.finish()


def cell_straw(seed):
    c = Cell(seed)
    rng = c.rng
    shape = np.clip(c.blob(200, 200, 185, 0.6) * (0.3 + 1.1 * c.noise(45.0)), 0, 1)
    c.blend(shape * 0.8, STRAW * 0.7, 0.7, 0.85)
    c.straw(shape, 900)
    for _ in range(9):                                                  # broken slats
        x, y, a, ln = rng.uniform(70, 330), rng.uniform(70, 330), rng.uniform(0, TAU), rng.uniform(20, 48)
        ca, sa = math.cos(a), math.sin(a)
        c.poly([(x + px * ca - py * sa, y + px * sa + py * ca) for px, py in ((-ln, -5), (ln, -5), (ln, 5), (-ln, 5))],
               WOOD * rng.uniform(0.8, 1.2), 1.0, 0.8, 1.0, 2.0)
    return c.finish()


def cell_fern_beds(seed):
    """The fern ravine's trade (a reader of the pictures knew the room from its painted name only: "an earth floor
    with wild-looking plants"): two peat beds side by side, edged with boards, a drip pipe down the middle of each.
    The ferns themselves stand on it as plants. The beds run along U."""
    c = Cell(seed)
    rng = c.rng
    moss = np.array((0.15, 0.2, 0.07))
    pipe = np.array((0.2, 0.21, 0.22))
    for y0, y1 in ((48.0, 182.0), (218.0, 352.0)):
        x0, x1 = 12.0, 388.0
        img = Image.new("L", (N, N), 0)
        ImageDraw.Draw(img).rectangle([x0 * CM, y0 * CM, x1 * CM, y1 * CM], fill=255)
        bed = c.soft(img, 1.2)
        c.soil(bed, 0.97, 0.12)
        c.blend(bed * np.clip(c.noise(22.0, 2) * 1.8 - 0.75, 0, 1), moss, 0.7, 0.95)        # moss on the peat
        for a, b in (((x0, y0), (x1, y0)), ((x0, y1), (x1, y1)), ((x0, y0), (x0, y1)), ((x1, y0), (x1, y1))):   # the boards
            w = 7.0
            dx, dy = (0.0, w / 2.0) if a[1] == b[1] else (w / 2.0, 0.0)
            c.poly([(a[0] - dx, a[1] - dy), (b[0] + dx, b[1] - dy), (b[0] + dx, b[1] + dy), (a[0] - dx, a[1] + dy)],
                   WOOD * rng.uniform(0.75, 1.0), 1.0, 0.85, 1.0, 3.0)
        for k in range(1, 4):                                           # cross battens: four plots to a bed
            x = x0 + (x1 - x0) * k / 4.0 + rng.uniform(-3, 3)
            c.poly([(x - 3.0, y0), (x + 3.0, y0), (x + 3.0, y1), (x - 3.0, y1)], WOOD * rng.uniform(0.7, 0.95), 1.0, 0.85, 1.0, 2.0)
        ym = (y0 + y1) / 2.0 + rng.uniform(-4, 4)
        c.line((x0 + 6.0, ym), (x1 - 6.0, ym), 3.2, pipe, 1.0, 0.45)          # the drip pipe and its nozzles
        for k in range(9):
            x = x0 + 26.0 + k * 41.0
            c.poly([(x - 4.5, ym - 4.5), (x + 4.5, ym - 4.5), (x + 4.5, ym + 4.5), (x - 4.5, ym + 4.5)], pipe * 2.2, 1.0, 0.35, 1.0, 1.0)
            c.soil(c.blob(x, ym, 15.0, 0.8) * 0.9, 0.98, 0.0)                    # wet round the nozzle
    return c.finish()


# ---- planting beds (2026-12-13, owner: "de clutter the plants placements inside the green house. Make sure there are
# decals as well to help organize them"). The plants stand on these in rows; gh_terrain_gen.BED_TYPES holds the same
# plant spots (BED_SPOTS below, cell cm). Every bed is mirror-symmetric in both axes: colour B < 0.5 mirrors a cell.
BRICK = np.array((0.5, 0.24, 0.14))
MULCH = np.array((0.34, 0.24, 0.15))
PEAT = np.array((0.23, 0.15, 0.095))        # the beds' raked peat (lighter than SOIL: read as a void)
LABEL = np.array((0.86, 0.84, 0.76))
BED_SPOTS = {
    9: [(u, v) for v in (155.0, 245.0) for u in (65.0, 155.0, 245.0, 335.0)],
    10: [(200.0, 200.0)] + [(200.0 + 110.0 * math.cos(math.radians(a)), 200.0 + 110.0 * math.sin(math.radians(a)))
                            for a in (30, 90, 150, 210, 270, 330)],
    11: [(u, 200.0) for u in (50.0, 150.0, 250.0, 350.0)],
}


def _bed_common(c, shape, spots, hole=17.0):
    """Peat in `shape`, raked lines, a mulch disc at every plant spot (where the plant's foot stands)."""
    c.soil(shape, 0.98, 0.1)
    # read 47 (2 of 3 readers): the damp near-black peat read as "a void, an unlit or missing material" and its clump
    # normals as "blue speckle" in the sky light: a warmer, lighter peat, the normals calmed
    m = np.clip(shape, 0.0, 1.0)
    peat = PEAT[None, None, :] * (0.85 + 0.3 * c.noise(5.0, 3)[..., None])
    c.col = c.col * (1 - m[..., None]) + peat * m[..., None]
    c.nx *= 1.0 - 0.75 * m
    c.ny *= 1.0 - 0.75 * m
    for u, v in spots:
        disc = c.blob(u, v, hole * 1.35, 0.35)
        c.blend(disc * 0.9, MULCH * c.rng.uniform(0.9, 1.1), 0.98, 0.97)
        c.soil(c.blob(u, v, hole * 0.6, 0.6), 0.99, 0.0)


def _brick_edge(c, pts, w=8.0):
    """Bricks laid end to end round the closed outline pts (cell cm)."""
    rng = c.rng
    for (ax, ay), (bx, by) in zip(pts, pts[1:] + pts[:1]):
        ln = math.hypot(bx - ax, by - ay)
        n = max(1, int(ln / 22.0))
        ux, uy = (bx - ax) / ln, (by - ay) / ln
        for k in range(n):
            s0, s1 = k * ln / n + 1.0, (k + 1) * ln / n - 1.0
            p0, p1 = (ax + ux * s0, ay + uy * s0), (ax + ux * s1, ay + uy * s1)
            nx, ny = -uy * w / 2.0, ux * w / 2.0
            c.poly([(p0[0] - nx, p0[1] - ny), (p1[0] - nx, p1[1] - ny), (p1[0] + nx, p1[1] + ny), (p0[0] + nx, p0[1] + ny)],
                   BRICK * rng.uniform(0.75, 1.15), 1.0, 0.8, 1.0, 2.0)


def _labels(c, at):
    """White row labels (seen from above: small pale plates)."""
    for u, v in at:
        c.poly([(u - 5.0, v - 2.2), (u + 5.0, v - 2.2), (u + 5.0, v + 2.2), (u - 5.0, v + 2.2)], LABEL, 1.0, 0.5, 1.0, 1.5)


def cell_bed_rows(seed):
    """A brick-edged bed, two planted rows of four, raked between, labels at both ends of each row."""
    c = Cell(seed)
    u0, u1, v0, v1 = 20.0, 380.0, 110.0, 290.0
    img = Image.new("L", (N, N), 0)
    ImageDraw.Draw(img).rectangle([u0 * CM, v0 * CM, u1 * CM, v1 * CM], fill=255)
    bed = c.soft(img, 1.0)
    _bed_common(c, bed, BED_SPOTS[9])
    for v in (200.0,):
        c.line((u0 + 10, v), (u1 - 10, v), 2.2, SOIL * 0.55, 0.9, 0.97)
    _brick_edge(c, [(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
    _labels(c, [(u, v) for v in (155.0, 245.0) for u in (33.0, 367.0)])
    return c.finish()


def cell_bed_hex(seed):
    """A hexagonal bed (the house's honeycomb), brick edge, one plant in the middle and six round it."""
    c = Cell(seed)
    pts = [(200.0 + 182.0 * math.cos(math.radians(a)), 200.0 + 182.0 * math.sin(math.radians(a))) for a in range(0, 360, 60)]
    img = Image.new("L", (N, N), 0)
    ImageDraw.Draw(img).polygon([(x * CM, y * CM) for x, y in pts], fill=255)
    bed = c.soft(img, 1.0)
    _bed_common(c, bed, BED_SPOTS[10])
    ring = np.abs(np.hypot(c.x - 200.0, c.y - 200.0) - 58.0) < 1.4
    c.blend(ring.astype(float) * bed * 0.8, SOIL * 0.55, 0.9, 0.97)           # the raked ring between centre and six
    _brick_edge(c, pts)
    _labels(c, [(200.0 + 150.0 * math.cos(math.radians(a)), 200.0 + 150.0 * math.sin(math.radians(a))) for a in (0, 180)])
    return c.finish()


def cell_bed_hex_plain(seed):
    """The hexagonal bed without planting holes: laid under plants that already stand (the reactive plants), whose
    feet do not fall on the six-and-one spots (read 48, 2 of 3: "the plants sit beside the holes, every hole empty")."""
    c = Cell(seed)
    pts = [(200.0 + 182.0 * math.cos(math.radians(a)), 200.0 + 182.0 * math.sin(math.radians(a))) for a in range(0, 360, 60)]
    img = Image.new("L", (N, N), 0)
    ImageDraw.Draw(img).polygon([(x * CM, y * CM) for x, y in pts], fill=255)
    bed = c.soft(img, 1.0)
    _bed_common(c, bed, [])
    _brick_edge(c, pts)
    _labels(c, [(200.0 + 150.0 * math.cos(math.radians(a)), 200.0 + 150.0 * math.sin(math.radians(a))) for a in (0, 180)])
    return c.finish()


def cell_bed_border(seed):
    """A narrow border bed to lay end to end along a wall: board edges, one row of four, battens at both ends."""
    c = Cell(seed)
    rng = c.rng
    u0, u1, v0, v1 = 14.0, 386.0, 150.0, 250.0
    img = Image.new("L", (N, N), 0)
    ImageDraw.Draw(img).rectangle([u0 * CM, v0 * CM, u1 * CM, v1 * CM], fill=255)
    bed = c.soft(img, 1.0)
    _bed_common(c, bed, BED_SPOTS[11])
    for v in (v0, v1):
        c.poly([(u0, v - 4.0), (u1, v - 4.0), (u1, v + 4.0), (u0, v + 4.0)], WOOD * rng.uniform(0.8, 1.0), 1.0, 0.85, 1.0, 3.0)
    for u in (u0 + 4.0, u1 - 4.0):
        c.poly([(u - 4.0, v0), (u + 4.0, v0), (u + 4.0, v1), (u - 4.0, v1)], WOOD * rng.uniform(0.7, 0.9), 1.0, 0.85, 1.0, 3.0)
    _labels(c, [(100.0, 200.0), (300.0, 200.0)])
    return c.finish()


BUILD = [lambda: cell_pot_rows(31, False), lambda: cell_pot_rows(32, True), lambda: cell_soil_heap(33),
         lambda: cell_barrow_trail(34), lambda: cell_shards(35), lambda: cell_sacks(36), lambda: cell_pallets(37),
         lambda: cell_straw(38), lambda: cell_fern_beds(39), lambda: cell_bed_rows(40), lambda: cell_bed_hex(41),
         lambda: cell_bed_border(42), lambda: cell_bed_hex_plain(43)]


def main():
    os.makedirs(OUT, exist_ok=True)
    size = CELL * 4
    bco = Image.new("RGBA", (size, size), (40, 30, 22, 0))
    nrs = Image.new("RGBA", (size, size), (128, 128, 204, 0))
    sheet = Image.new("RGB", (CELL * 4, CELL * 4), (0, 0, 0))
    ground = Image.new("RGB", (CELL, CELL), (128, 124, 116))               # the hall's concrete
    for i, fn in enumerate(BUILD):
        b, n = fn()
        at = ((i % 4) * CELL, (i // 4) * CELL)
        bco.paste(b, at)
        nrs.paste(n, at)
        card = ground.copy()
        card.paste(b.convert("RGB"), (0, 0), b.split()[3])
        sheet.paste(card, at)
        print("cell %d %-12s opacity mean %.3f max %.2f" % (i, NAMES[i], np.asarray(b)[..., 3].mean() / 255.0,
                                                           np.asarray(b)[..., 3].max() / 255.0))
    bco.save(os.path.join(OUT, "T_GH_TradeDecal_BCO.png"))
    nrs.save(os.path.join(OUT, "T_GH_TradeDecal_NRS.png"))
    sheet.save(os.path.join(OUT, "trade_sheet.png"))
    print("WROTE", OUT)


if __name__ == "__main__":
    main()
