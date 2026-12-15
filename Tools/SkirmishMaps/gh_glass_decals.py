"""SK_Greenhouse round 2d: broken-glass ground decals, drawn here (numpy + PIL, no Unreal, no Blender).

    python gh_glass_decals.py            -> Saved/SkirmishMaps/Greenhouse/decals/T_GH_GlassDecal_BCO.png / _NRS.png
                                            + sheet.png (the eight cells on a ground-grey card, for a look)

The atlas follows M_BerlinRubbleDecal's contract (Tools/BerlinMap/rubbledecals/rubble_ue_build.py), because the
decals are instances of that master: 4 x 4 cells, cell 0 top left, one cell = 400 cm on the ground at scale 1.
    BCO  rgb colour (sRGB), a opacity
    NRS  r, g normal x, y (0.5 = flat), b roughness, a 1 on pieces (glass) / 0 on the bed (dust, rust)
The atlas top edge is the side a fan cell comes from (cell 4: the wall it lies against).

Cells (NAMES): 0 HexPaneShatter   a whole 2.5 m hexagon pane starred where it fell
               1 HexPaneBroken    the same with half its pieces thrown clear
               2 HoneycombPrint   rust print of a piece of fallen honeycomb frame, glass left in some cells
               3 HexShardField    scattered pieces of hexagon panes
               4 CrumbFan         crumbs and splinters fanning from the top edge (a wall foot)
               5 GlassDust        glass dust and crumbs, no large pieces
               6 TwinHex          two joined panes, one starred, one half gone
               7 SmallTiles       small whole hexagon panes that slid apart
"""
import math
import os
import random

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/decals"
NAMES = ["HexPaneShatter", "HexPaneBroken", "HoneycombPrint", "HexShardField", "CrumbFan", "GlassDust", "TwinHex",
         "SmallTiles"]
CELL = 512                 # texels per cell in the atlas
SS = 2                     # drawn at twice that
N = CELL * SS
CM = N / 400.0             # drawing texels per cm
TAU = 2.0 * math.pi
HEX_R = 250.0 / math.sqrt(3.0)          # the roof cell, as in gen_gh_r2.py

DUST = (0.60, 0.66, 0.61)               # glass dust on the floor
GLASS = (0.25, 0.34, 0.30)              # what shows through a dirty pane lying on the ground
EDGE = (0.78, 0.90, 0.85)               # a pane's broken edge
RUST = (0.30, 0.17, 0.09)


def hex_pts(r, c=(200.0, 200.0), a0=0.0):
    return [(c[0] + r * math.cos(a0 + TAU * i / 6), c[1] + r * math.sin(a0 + TAU * i / 6)) for i in range(6)]


def clip_poly(pts, a, b, c):
    out = []
    for i, p in enumerate(pts):
        q = pts[(i + 1) % len(pts)]
        dp, dq = a * p[0] + b * p[1] - c, a * q[0] + b * q[1] - c
        if dp <= 0:
            out.append(p)
        if (dp < 0 < dq) or (dq < 0 < dp):
            t = dp / (dp - dq)
            out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return out


def shatter(rng, poly, hit, spokes=8, rings=(0.3, 0.62)):
    """Cracks from `hit` to the edge of a convex polygon and rings of cracks round it (gen_gh_r2.shatter with more
    than one ring). Returns the pieces."""
    n = len(poly)
    hx, hy = hit
    turn = rng.uniform(0, TAU)
    cuts = []
    for i in range(spokes):
        a = turn + TAU * (i + rng.uniform(-0.28, 0.28)) / spokes
        dx, dy = math.cos(a), math.sin(a)
        best = None
        for k in range(n):
            (x0, y0), (x1, y1) = poly[k], poly[(k + 1) % n]
            ex, ey = x1 - x0, y1 - y0
            den = dx * ey - dy * ex
            if abs(den) < 1e-9:
                continue
            t = ((x0 - hx) * ey - (y0 - hy) * ex) / den
            u = ((x0 - hx) * dy - (y0 - hy) * dx) / den
            if t > 1e-6 and -1e-6 <= u <= 1 + 1e-6 and (best is None or t < best[0]):
                best = (t, k + min(max(u, 0.0), 1.0), (hx + dx * t, hy + dy * t))
        if best:
            cuts.append(best)
    cuts.sort(key=lambda c: c[1])
    fr = [[f * rng.uniform(0.75, 1.25) for f in rings] for _ in cuts]
    out = []
    for i, (t, par, e) in enumerate(cuts):
        j = (i + 1) % len(cuts)
        t2, par2, e2 = cuts[j]
        rim = [e]
        k = int(math.floor(par)) + 1
        end = par2 if par2 > par else par2 + n
        while k < end - 1e-9:
            rim.append(poly[k % n])
            k += 1
        rim.append(e2)

        def on(spoke_end, f):
            return (hx + (spoke_end[0] - hx) * f, hy + (spoke_end[1] - hy) * f)

        inner = [(hx, hy)]
        for r in range(len(rings)):
            a_, b_ = on(e, fr[i][r]), on(e2, fr[j][r])
            out.append(inner + [a_, b_] if len(inner) == 1 else [inner[0], a_, b_, inner[1]])
            inner = [a_, b_]
        out.append([inner[0]] + rim + [inner[1]] if len(inner) == 2 else inner + rim)
    return out


class Cell:
    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.np = np.random.default_rng(seed)
        self.col = np.zeros((N, N, 3)) + np.array(DUST)
        self.a = np.zeros((N, N))
        self.rough = np.full((N, N), 0.8)
        self.nx = np.zeros((N, N))
        self.ny = np.zeros((N, N))
        self.piece = np.zeros((N, N))
        self.shadow = np.zeros((N, N))
        yy, xx = np.mgrid[0:N, 0:N]
        self.x, self.y = xx / CM, yy / CM               # cm, y down the image
        self.film = np.clip(self.noise(9.0) * 1.5 - 0.35, 0, 1) * (0.5 + 0.5 * self.noise(1.5, 2))

    def noise(self, scale_cm, octaves=3):
        out = np.zeros((N, N))
        amp, tot = 1.0, 0.0
        for o in range(octaves):
            out += amp * ndimage.gaussian_filter(self.np.random((N, N)), scale_cm * CM / (2 ** o))
            tot += amp
            amp *= 0.5
        out -= out.min()
        return out / max(out.max(), 1e-9)

    def blend(self, m, col, alpha, rough, piece=0.0):
        """Lays colour / roughness over what is there with the mask m (0..1) and raises the opacity to alpha * m."""
        m3 = m[..., None]
        self.col = self.col * (1 - m3) + np.array(col) * m3
        self.rough = self.rough * (1 - m) + rough * m
        self.piece = self.piece * (1 - m) + piece * m
        self.a = np.maximum(self.a * (1 - m * 0.0), alpha * m + self.a * (1 - m))

    def dust(self, shape, strength=0.5, grain=0.6):
        """shape: 0..1 field of where dust lies. Patchy, with a fine grain."""
        m = np.clip(shape * (0.35 + 0.9 * self.noise(22.0)) * (1.0 - grain + grain * self.noise(1.2, 2)), 0, 1)
        self.blend(m, DUST, strength, 0.78)

    def blob(self, cx, cy, r, soft=0.5):
        d = np.hypot(self.x - cx, self.y - cy) / r
        return np.clip((1.0 - d) / soft, 0, 1)

    def mask(self, poly):
        img = Image.new("L", (N, N), 0)
        ImageDraw.Draw(img).polygon([(x * CM, y * CM) for x, y in poly], fill=255)
        return img

    def shard(self, poly, tilt=0.1, cracks=0):
        """One piece of pane on the ground: dark see-through body, bright broken edge, its own slight tilt."""
        if len(poly) < 3:
            return
        img = self.mask(poly)
        m = np.asarray(img) / 255.0
        if m.sum() < 30:
            return
        inner = np.asarray(img.filter(ImageFilter.MinFilter(2 * int(round(0.9 * CM)) + 1))) / 255.0
        edge = np.clip(m - inner, 0, 1)
        self.shadow = np.maximum(self.shadow, ndimage.shift(m, (2.2 * CM, 1.6 * CM), order=0))
        rng = self.rng
        # one brightness per piece (no hue jumps), under a patchy film of dirt that also dulls it
        body = np.array(GLASS) * rng.uniform(0.78, 1.15) + np.array((0.0, 0.02, 0.005)) * rng.uniform(-1, 1)
        film = self.film[..., None]
        m3 = m[..., None]
        self.col = self.col * (1 - m3) + (body * (1 - 0.45 * film) + np.array(DUST) * 0.45 * film) * m3
        self.a = rng.uniform(0.5, 0.66) * (0.75 + 0.25 * self.film) * m + self.a * (1 - m)
        self.rough = self.rough * (1 - m) + (rng.uniform(0.1, 0.2) + 0.35 * self.film) * m
        self.piece = self.piece * (1 - m) + m
        a = rng.uniform(0, TAU)
        t = rng.uniform(0.3, 1.0) * tilt
        self.nx = self.nx * (1 - m) + math.cos(a) * t * m
        self.ny = self.ny * (1 - m) + math.sin(a) * t * m
        for _ in range(cracks):                                        # a hairline that did not part the piece
            i = rng.randrange(len(poly))
            p, q = poly[i], poly[(i + len(poly) // 2) % len(poly)]
            ln = Image.new("L", (N, N), 0)
            ImageDraw.Draw(ln).line([(p[0] * CM, p[1] * CM), (q[0] * CM, q[1] * CM)], fill=255, width=max(1, int(0.5 * CM)))
            lm = np.asarray(ln) / 255.0 * inner
            self.blend(lm, EDGE, 0.8, 0.35, 1.0)
        self.blend(edge, EDGE, 0.95, 0.32, 1.0)
        cx = sum(p[0] for p in poly) / len(poly)
        cy = sum(p[1] for p in poly) / len(poly)
        d = np.hypot(self.x - cx, self.y - cy) + 1e-6
        self.nx += edge * (self.x - cx) / d * 0.35                     # the edge catches light from outside
        self.ny += edge * (self.y - cy) / d * 0.35

    def crumbs(self, shape, count, size=(0.5, 1.6)):
        """Glass crumbs: bright specks where `shape` (0..1) says, each with its own facet."""
        rng = self.rng
        img = Image.new("L", (N, N), 0)
        dr = ImageDraw.Draw(img)
        nimg = Image.new("L", (N, N), 128)
        ndr = ImageDraw.Draw(nimg)
        placed = tries = 0
        while placed < count and tries < count * 30:
            tries += 1
            x, y = rng.uniform(4, 396), rng.uniform(4, 396)
            if rng.random() > shape[int(y * CM), int(x * CM)]:
                continue
            r = rng.uniform(*size)
            a0 = rng.uniform(0, TAU)
            k = rng.choice((3, 3, 4))
            poly = [((x + math.cos(a0 + TAU * i / k + rng.uniform(-0.4, 0.4)) * r * rng.uniform(0.6, 1.0)) * CM,
                     (y + math.sin(a0 + TAU * i / k + rng.uniform(-0.4, 0.4)) * r * rng.uniform(0.6, 1.0)) * CM)
                    for i in range(k)]
            dr.polygon(poly, fill=rng.randint(170, 255))
            ndr.polygon(poly, fill=rng.randint(40, 215))
            placed += 1
        m = np.asarray(img) / 255.0
        self.blend(m, EDGE, 0.9, 0.3, 1.0)
        f = (np.asarray(nimg) / 255.0 - 0.5) * 0.7
        self.nx += (m > 0) * f
        self.ny += (m > 0) * np.roll(f, 7, axis=1)

    def line(self, p, q, width_cm, col, alpha, rough):
        img = Image.new("L", (N, N), 0)
        ImageDraw.Draw(img).line([(p[0] * CM, p[1] * CM), (q[0] * CM, q[1] * CM)], fill=255, width=max(1, int(width_cm * CM)))
        m = np.asarray(img.filter(ImageFilter.GaussianBlur(0.6 * CM))) / 255.0
        m = m * (0.35 + 0.85 * self.noise(5.0, 2))
        self.blend(np.clip(m, 0, 1), col, alpha, rough)

    def finish(self):
        """Shadow under the pieces, the edge fade, and down to the atlas size."""
        sh = np.clip(ndimage.gaussian_filter(self.shadow, 1.2 * CM) - self.piece, 0, 1)
        m3 = (sh * 0.75)[..., None]
        self.col = self.col * (1 - m3) + np.array((0.05, 0.06, 0.055)) * m3
        self.a = np.maximum(self.a, sh * 0.42)
        border = np.minimum(np.minimum(self.x, 400 - self.x), np.minimum(self.y, 400 - self.y))
        self.a *= np.clip((border - 3.0) / 14.0, 0, 1)                  # nothing reaches the cell's rim
        ln = np.sqrt(np.clip(1.0 - self.nx ** 2 - self.ny ** 2, 0.05, 1))
        scale = np.minimum(1.0, 0.95 / np.maximum(np.hypot(self.nx, self.ny), 1e-6))
        nx, ny = self.nx * scale, self.ny * scale
        bco = np.dstack([self.col, self.a])
        nrs = np.dstack([nx * 0.5 + 0.5, -ny * 0.5 + 0.5, self.rough, self.piece])        # green up
        out = []
        for arr in (bco, nrs):
            img = Image.fromarray((np.clip(arr, 0, 1) * 255.0 + 0.5).astype(np.uint8), "RGBA")
            out.append(img.resize((CELL, CELL), Image.BOX))
        return out


def scatter_pieces(c, pieces, hit, keep, throw, turn=0.5):
    """Lays the pieces of a pane: kept ones barely move, the rest are thrown outward from `hit` and turned."""
    rng = c.rng
    for piece in pieces:
        cx = sum(p[0] for p in piece) / len(piece)
        cy = sum(p[1] for p in piece) / len(piece)
        d = math.hypot(cx - hit[0], cy - hit[1]) or 1.0
        far = rng.random() > keep
        push = rng.uniform(*throw) if far else rng.uniform(0.5, 3.0)
        ang = rng.uniform(-turn, turn) * (3.0 if far else 0.12)
        ox, oy = (cx - hit[0]) / d * push, (cy - hit[1]) / d * push
        ca, sa = math.cos(ang), math.sin(ang)
        moved = []
        for x, y in piece:
            g = max(0.0, 1.0 - 0.9 / max(math.hypot(x - cx, y - cy), 1e-6))       # 0.9 cm in from each crack
            dx, dy = (x - cx) * g, (y - cy) * g
            moved.append((cx + ox + dx * ca - dy * sa, cy + oy + dx * sa + dy * ca))
        if all(8 < x < 392 and 8 < y < 392 for x, y in moved):
            c.shard(moved, tilt=0.22 if far else 0.08, cracks=1 if rng.random() < 0.3 else 0)


def hex_fragment(rng, cx, cy, r):
    poly = hex_pts(r, (cx, cy), rng.uniform(0, TAU / 6))
    for _ in range(rng.choice((1, 1, 2))):
        a = rng.uniform(0, TAU)
        poly = clip_poly(poly, math.cos(a), math.sin(a), math.cos(a) * cx + math.sin(a) * cy + rng.uniform(0.0, 0.5) * r)
    return poly


def cell_hex_pane(seed, keep, throw):
    c = Cell(seed)
    rng = c.rng
    pane = hex_pts(HEX_R - 8.0, a0=rng.uniform(0, TAU / 6))
    hit = (200 + rng.uniform(-45, 45), 200 + rng.uniform(-45, 45))
    c.dust(c.blob(200, 200, 205, 0.35), 0.42)
    c.dust(c.blob(hit[0], hit[1], 70, 0.8), 0.6)
    scatter_pieces(c, shatter(rng, pane, hit, 9), hit, keep, throw)
    c.crumbs(np.clip(c.blob(hit[0], hit[1], 60, 0.9) + 0.12 * c.blob(200, 200, 190, 0.4), 0, 1), 420)
    return c.finish()


def cell_honeycomb(seed):
    c = Cell(seed)
    rng = c.rng
    r = 62.0
    w = r * math.sqrt(3.0)
    centres = [(200 + w * (i + 0.5 * (j % 2)) - w * 0.25, 200 + 1.5 * r * j) for j in (-1, 0, 1) for i in (-1, 0, 1)]
    centres = [p for p in centres if rng.random() < 0.8 and 75 < p[0] < 325]
    c.dust(c.blob(200, 200, 200, 0.4), 0.36)
    seen = set()
    for cx, cy in centres:
        q = hex_pts(r, (cx, cy), TAU / 12)
        for i in range(6):
            a, b = q[i], q[(i + 1) % 6]
            key = tuple(sorted(((round(a[0]), round(a[1])), (round(b[0]), round(b[1])))))
            if key in seen or rng.random() < 0.12:
                continue
            seen.add(key)
            c.line(a, b, 9.0, RUST, 0.7, 0.92)
        if rng.random() < 0.6:                                         # glass left where the cell lay
            pane = hex_pts(r - 9.0, (cx, cy), TAU / 12)
            hit = (cx + rng.uniform(-20, 20), cy + rng.uniform(-20, 20))
            scatter_pieces(c, shatter(rng, pane, hit, 6, rings=(0.5,)), hit, 0.75, (8.0, 30.0))
    c.crumbs(c.blob(200, 200, 185, 0.6) * 0.5, 260)
    return c.finish()


def cell_shard_field(seed):
    c = Cell(seed)
    rng = c.rng
    c.dust(c.blob(200, 200, 200, 0.45), 0.4)
    for _ in range(26):
        a, d = rng.uniform(0, TAU), abs(rng.gauss(0, 78))
        x, y = 200 + math.cos(a) * d, 200 + math.sin(a) * d
        r = rng.uniform(16, 46)
        if 55 < x < 345 and 55 < y < 345:
            c.shard(hex_fragment(rng, x, y, r), tilt=0.2, cracks=1 if rng.random() < 0.25 else 0)
    c.crumbs(c.blob(200, 200, 190, 0.6) * 0.6, 380)
    return c.finish()


def cell_crumb_fan(seed):
    c = Cell(seed)
    rng = c.rng
    fan = np.clip(1.0 - c.y / 330.0, 0, 1) ** 1.3 * np.clip(1.0 - np.abs(c.x - 200) / (70 + c.y * 0.55), 0, 1)
    c.dust(np.clip(fan * 1.5, 0, 1), 0.55)
    for _ in range(16):
        y = abs(rng.gauss(0, 85)) + 22
        x = 200 + rng.uniform(-1, 1) * (40 + y * 0.45)
        if y < 330:
            c.shard(hex_fragment(rng, x, y, rng.uniform(9, 24)), tilt=0.25)
    c.crumbs(np.clip(fan * 1.3, 0, 1), 620)
    return c.finish()


def cell_dust(seed):
    c = Cell(seed)
    rng = c.rng
    shape = np.clip(c.blob(200, 200, 195, 0.6) * (0.4 + 1.1 * c.noise(40.0)), 0, 1)
    c.dust(shape, 0.6, 0.5)
    for _ in range(6):
        a, d = rng.uniform(0, TAU), rng.uniform(0, 120)
        c.shard(hex_fragment(rng, 200 + math.cos(a) * d, 200 + math.sin(a) * d, rng.uniform(7, 15)), tilt=0.25)
    c.crumbs(shape * 0.8, 520, size=(0.4, 1.2))
    return c.finish()


def cell_twin(seed):
    c = Cell(seed)
    rng = c.rng
    r = 100.0
    h = r * math.sqrt(3.0) / 2
    c.dust(c.blob(200, 200, 205, 0.35), 0.4)
    for k, (cx, keep) in enumerate(((200 - h - 2, 0.92), (200 + h + 2, 0.5))):
        pane = hex_pts(r - 6.0, (cx, 200), TAU / 12)
        hit = (cx + rng.uniform(-30, 30), 200 + rng.uniform(-30, 30))
        scatter_pieces(c, shatter(rng, pane, hit, 7), hit, keep, (12.0, 55.0))
        c.crumbs(c.blob(hit[0], hit[1], 45, 0.9), 150)
    for i in range(6):                                                 # rust where the shared member lay
        q = hex_pts(r, (200 - h - 2, 200), TAU / 12)
        if rng.random() < 0.55:
            c.line(q[i], q[(i + 1) % 6], 7.0, RUST, 0.5, 0.92)
    return c.finish()


def cell_small_tiles(seed):
    c = Cell(seed)
    rng = c.rng
    c.dust(c.blob(200, 200, 190, 0.5), 0.32)
    r = 40.0
    w = r * math.sqrt(3.0)
    for j in (-1, 0, 1):
        for i in (-1, 0, 1):
            if rng.random() < 0.22:
                continue
            cx = 200 + w * (i + 0.5 * (j % 2)) - w * 0.25 + rng.uniform(-9, 9)
            cy = 200 + 1.5 * r * j + rng.uniform(-9, 9)
            pane = hex_pts(r - 3.0, (cx, cy), TAU / 12 + rng.uniform(-0.25, 0.25))
            if rng.random() < 0.4:
                hit = (cx + rng.uniform(-15, 15), cy + rng.uniform(-15, 15))
                scatter_pieces(c, shatter(rng, pane, hit, 4, rings=()), hit, 0.85, (6.0, 20.0))
            else:
                c.shard(pane, tilt=0.07, cracks=1 if rng.random() < 0.5 else 0)
    c.crumbs(c.blob(200, 200, 170, 0.6) * 0.4, 200)
    return c.finish()


BUILD = [lambda: cell_hex_pane(11, 0.9, (10.0, 26.0)), lambda: cell_hex_pane(12, 0.5, (22.0, 75.0)),
         lambda: cell_honeycomb(13), lambda: cell_shard_field(14), lambda: cell_crumb_fan(15), lambda: cell_dust(16),
         lambda: cell_twin(17), lambda: cell_small_tiles(18)]


def main():
    os.makedirs(OUT, exist_ok=True)
    size = CELL * 4
    bco = Image.new("RGBA", (size, size), tuple(int(c * 255) for c in DUST) + (0,))
    nrs = Image.new("RGBA", (size, size), (128, 128, 204, 0))
    sheet = Image.new("RGB", (CELL * 4, CELL * 2), (0, 0, 0))
    ground = Image.new("RGB", (CELL, CELL), (96, 92, 84))
    for i, fn in enumerate(BUILD):
        b, n = fn()
        at = ((i % 4) * CELL, (i // 4) * CELL)
        bco.paste(b, at)
        nrs.paste(n, at)
        card = ground.copy()
        card.paste(b.convert("RGB"), (0, 0), b.split()[3])
        sheet.paste(card, at)
        print("cell %d %-16s opacity mean %.3f max %.2f" % (i, NAMES[i], np.asarray(b)[..., 3].mean() / 255.0,
                                                           np.asarray(b)[..., 3].max() / 255.0))
    bco.save(os.path.join(OUT, "T_GH_GlassDecal_BCO.png"))
    nrs.save(os.path.join(OUT, "T_GH_GlassDecal_NRS.png"))
    sheet.save(os.path.join(OUT, "sheet.png"))
    print("WROTE", OUT)


if __name__ == "__main__":
    main()
