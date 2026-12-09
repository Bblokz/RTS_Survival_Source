"""Footprint decal atlases for scorched-city ruins (Field_DesertFelsentor round 6, pass 8; owner request 2026-12-09).

Two 1024 x 1024 atlases, 2 x 2 cells of 512 px each. Every cell is a piece of a building FOOTPRINT, the way RTS cities
read from above: the plot slab under a ruin with its kerb lip, kerb strips and corners to outline plots of any size,
paved yards, soot along wall bases, the floor-plan trace of a building that is gone, broken burnt slabs, and a dark grit
apron that fades slab into sand. Kept crisp and street-aligned (straight edges, joints, lips); soft organic blobs read
as pale "cookie stamps" at the RTS camera (Berlin rubble decal lesson).

    python foot_atlas.py --out <dir> [--src <exported textures dir>]

Writes per sheet S in (A, B):
  T_RTS_FootprintDecal_<S>_BCO.png  RGB albedo (sRGB), A opacity                         -> TC_Default, sRGB on
  T_RTS_FootprintDecal_<S>_NRS.png  R/G normal (+G = image down, DirectX, as the Berlin rubble atlas), B roughness,
                                    A solid mask (1 = slab/kerb/footing/chunk, 0 = soft bed: soot, grit, sand)
                                                                                         -> TC_Masks, sRGB off
  preview_<S>.png                   cells lit from the top left over the city ground grey and over desert sand
Cell c of a sheet sits at column c % 2, row c // 2 (row 0 = image top). Directional cells: the strip cells run
left-right (atlas U) and their image TOP is the building / slab side; the corner cell's slab is the top-left quadrant.
Strip cells are seamless left-right (periodic noise) and nearly full-bleed so they can be laid end to end.
Palette: matched to the rendered city ground (see the palette comment); grain from T_ScorchConcrete_color.
"""
import argparse
import math
import os

import cv2
import numpy as np

R = 1024            # working resolution per cell
OUT = 512           # cell size in the atlas
SRC_DEFAULT = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/footdecals/src"

# sRGB palette (0..1), pass 2 (owner, 2026-12-09: "fit the landscape colours"). Measured in the r8b captures: under the
# map's warm sun the city ground (ScorchConcrete layer) renders from an effective albedo of about sRGB 0.354/0.310/0.286,
# a muted pinkish brown; the first, neutral grey palette rendered paler and greyer than it. Every colour now sits in the
# ground's hue family: slabs a little lighter than the ground, the kerb lip pale pink-beige like the ground's joint
# lines, grit/ash/soot warm dark browns, blown sand = the ground's own tone (so it blends into the landscape).
GROUND_ALB = np.array([0.354, 0.310, 0.286])
CONCRETE = np.array([0.420, 0.368, 0.338])
CONCRETE_DARK = np.array([0.285, 0.245, 0.222])
KERB = np.array([0.545, 0.480, 0.435])
SOOT = np.array([0.062, 0.050, 0.044])
ASH = np.array([0.270, 0.232, 0.212])
SAND = np.array([0.395, 0.330, 0.285])
GRIT = np.array([0.215, 0.178, 0.160])
RUST = np.array([0.33, 0.21, 0.14])
GROUND_CITY = GROUND_ALB
GROUND_SAND = np.array([0.60, 0.48, 0.35])

SHEETS = {
    "A": [  # hard surface: plot slabs and their outlines
        dict(name="FoundationSlab", m=16.0, use="under a ruin, stretched to the building rect + 2-3 m (<= 1.5:1)"),
        dict(name="KerbStrip", m=12.0, use="plot edge / street front; runs along U, image top = slab side"),
        dict(name="KerbCorner", m=8.0, use="plot corner; slab = top-left quadrant, arms run to the right and bottom"),
        dict(name="PavedYard", m=12.0, use="yards inside fenced lots, empty plots"),
    ],
    "B": [  # burn and ruin
        dict(name="WallBaseSoot", m=10.0, use="along wall bases; runs along U, image top = wall line"),
        dict(name="FloorPlanTrace", m=14.0, use="a building that is gone: footings, room lines, burnt floor"),
        dict(name="BrokenBurntSlab", m=10.0, use="broken, charred slab plates beside ruins and in yards"),
        dict(name="GritApron", m=10.0, use="dark grit and ash fading slab corners into sand; breaks repetition"),
    ],
}


# ------------------------------------------------------------------------------------------------------ helpers
def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def blur(img, sigma):
    return cv2.GaussianBlur(img, (0, 0), sigma, borderType=cv2.BORDER_REFLECT)


def fbm(rng, base, octaves=5, gain=0.55, wrap=False):
    """value-noise fBm in 0..1 at R x R; wrap=True makes it periodic left-right (for strip cells)."""
    out = np.zeros((R, R), np.float32)
    amp, tot, cells = 1.0, 0.0, base
    for _ in range(octaves):
        if wrap:
            g = rng.random((cells + 1, cells)).astype(np.float32)
            g3 = np.hstack([g, g, g, g[:, :1]])
            big = cv2.resize(g3, (3 * R + R // cells, R), interpolation=cv2.INTER_CUBIC)
            out += amp * big[:, R:2 * R]
        else:
            g = rng.random((cells + 1, cells + 1)).astype(np.float32)
            out += amp * cv2.resize(g, (R, R), interpolation=cv2.INTER_CUBIC)
        tot += amp
        amp *= gain
        cells *= 2
    out /= tot
    lo, hi = np.percentile(out, 1), np.percentile(out, 99)
    return np.clip((out - lo) / (hi - lo + 1e-6), 0, 1)


def grid():
    yy, xx = np.mgrid[0:R, 0:R].astype(np.float32)
    return xx / (R - 1), yy / (R - 1)


class Src:
    """detail from the map's own textures (luminance, zero-mean), so the decals share the ground's grain."""

    def __init__(self, src):
        self.conc = None
        p = os.path.join(src, "T_ScorchConcrete_color.png")
        if os.path.exists(p):
            im = cv2.imread(p, cv2.IMREAD_COLOR).astype(np.float32) / 255.0
            self.conc = im.mean(-1)
        p = os.path.join(src, "T_ScorchAtlas_Diffuse.png")
        self.atlas = cv2.imread(p, cv2.IMREAD_COLOR).astype(np.float32) / 255.0 if os.path.exists(p) else None

    def concrete_detail(self, rng, scale=0.35, wrap=False):
        """a crop of the ground concrete texture, high-passed (no slab joints of its own), in -0.5..0.5."""
        if self.conc is None:
            return fbm(rng, 24, 4, wrap=wrap) - 0.5
        h, w = self.conc.shape
        s = int(min(h, w) * scale)
        y, x = rng.integers(0, h - s), rng.integers(0, w - s)
        c = cv2.resize(self.conc[y:y + s, x:x + s], (R, R), interpolation=cv2.INTER_AREA)
        if wrap:   # crossfade the ends so it tiles left-right
            k = R // 6
            ramp = np.linspace(0, 1, k, dtype=np.float32)[None, :]
            c[:, :k] = c[:, :k] * ramp + c[:, R - k:] * (1 - ramp)
            c = np.hstack([c[:, :R - k], c[:, :k]])
            c = cv2.resize(c, (R, R), interpolation=cv2.INTER_AREA)
        hp = c - blur(c, 18)
        return np.clip(hp / (np.std(hp) * 4 + 1e-6), -0.5, 0.5)


def cracks(rng, n, length=(120, 420), width=(1, 3), mask=None, wrap=False, step=6.0, jitter=0.45, branch=0.08):
    """random-walk crack network: returns a 0..1 mask (1 = crack)."""
    img = np.zeros((R, R), np.float32)
    count = 0
    tries = 0
    while count < n and tries < n * 20:
        tries += 1
        x, y = rng.uniform(0, R), rng.uniform(0, R)
        if mask is not None and mask[int(y), int(x)] < 0.5:
            continue
        count += 1
        stack = [(x, y, rng.uniform(0, 2 * math.pi), rng.uniform(*length), rng.integers(width[0], width[1] + 1))]
        while stack:
            x, y, a, L, w = stack.pop()
            pts = [(x, y)]
            t = 0.0
            while t < L:
                a += rng.normal(0, jitter)
                x += math.cos(a) * step
                y += math.sin(a) * step
                if wrap:
                    x %= R
                if not (0 <= x < R and 0 <= y < R):
                    break
                pts.append((x, y))
                t += step
                if rng.random() < branch * step / 40.0 and w > 1:
                    stack.append((x, y, a + rng.choice((-1, 1)) * rng.uniform(0.5, 1.2), L * 0.4, max(1, w - 1)))
            for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
                if abs(x1 - x0) > R / 2:
                    continue
                cv2.line(img, (int(x0), int(y0)), (int(x1), int(y1)), 1.0, int(w), cv2.LINE_AA)
    return np.clip(img, 0, 1)


def specks(rng, density, size=(1, 4), mask=None):
    """small debris specks: (height mask 0..1, tone 0..1)."""
    img = np.zeros((R, R), np.float32)
    tone = np.zeros((R, R), np.float32)
    n = int(density * R * R / 1000.0)
    xs, ys = rng.uniform(0, R, n), rng.uniform(0, R, n)
    for x, y in zip(xs, ys):
        if mask is not None and rng.random() > mask[int(y), int(x)]:
            continue
        s = rng.integers(size[0], size[1] + 1)
        pts = np.array([[x + math.cos(t) * s * rng.uniform(0.6, 1.3), y + math.sin(t) * s * rng.uniform(0.6, 1.3)]
                        for t in np.linspace(0, 2 * math.pi, 6, endpoint=False)], np.int32)
        v = rng.uniform(0.6, 1.0)
        cv2.fillConvexPoly(img, pts, v, cv2.LINE_AA)
        cv2.fillConvexPoly(tone, pts, rng.uniform(0.0, 1.0), cv2.LINE_AA)
    return np.clip(img, 0, 1), tone


def chunks(rng, n, size=(6, 22), mask=None):
    """broken concrete lumps: polygon height bumps (metres-ish 0..1) and their mask."""
    img = np.zeros((R, R), np.float32)
    k = 0
    tries = 0
    while k < n and tries < n * 30:
        tries += 1
        x, y = rng.uniform(0, R), rng.uniform(0, R)
        if mask is not None and rng.random() > mask[int(y), int(x)]:
            continue
        k += 1
        s = rng.uniform(*size)
        m = rng.integers(4, 8)
        a0 = rng.uniform(0, 2 * math.pi)
        pts = np.array([[x + math.cos(a0 + t) * s * rng.uniform(0.55, 1.15),
                         y + math.sin(a0 + t) * s * rng.uniform(0.35, 1.0)]
                        for t in np.sort(rng.uniform(0, 2 * math.pi, m))], np.int32)
        cv2.fillPoly(img, [pts], rng.uniform(0.5, 1.0), cv2.LINE_AA)
    return img


def rect_dist(u, v, u0, u1, v0, v1):
    """signed distance (in cell units) to an axis-aligned rect, negative inside."""
    du = np.maximum(u0 - u, u - u1)
    dv = np.maximum(v0 - v, v - v1)
    out = np.hypot(np.maximum(du, 0), np.maximum(dv, 0))
    inside = np.minimum(np.maximum(du, dv), 0)
    return out + inside


def lip_profile(d, width, px):
    """raised kerb lip across a signed distance d (negative = slab side): height profile 0..1 and the lip mask."""
    lip = smoothstep(-width - 2 * px, -width + 2 * px, d) * (1 - smoothstep(-2 * px, 2 * px, d))
    return lip


# --------------------------------------------------------------------------------------------------------- cells
def new_cell():
    return dict(alb=np.zeros((R, R, 3), np.float32), a=np.zeros((R, R), np.float32), h=np.zeros((R, R), np.float32),
                rough=np.full((R, R), 0.9, np.float32), mask=np.zeros((R, R), np.float32))


def concrete_surface(rng, src, base=CONCRETE, soot=0.0, wrap=False):
    det = src.concrete_detail(rng, wrap=wrap)
    n1 = fbm(rng, 5, 4, wrap=wrap)
    n2 = fbm(rng, 18, 4, wrap=wrap)
    tone = 0.97 + 0.42 * det + 0.14 * (n1 - 0.5) + 0.08 * (n2 - 0.5)
    col = base[None, None, :] * tone[..., None]
    if soot > 0:
        s = smoothstep(0.45, 0.85, fbm(rng, 4, 5, wrap=wrap)) * soot
        col = col * (1 - s[..., None]) + SOOT[None, None, :] * s[..., None] * 1.6
    return col, det


def joints(u, v, pitch_u, pitch_v, px, width=1.4, offset=(0.0, 0.0)):
    """expansion joints every pitch (cell units): returns 0..1 line mask."""
    gu = np.abs(((u + offset[0]) / pitch_u + 0.5) % 1.0 - 0.5) * pitch_u
    gv = np.abs(((v + offset[1]) / pitch_v + 0.5) % 1.0 - 0.5) * pitch_v
    d = np.minimum(gu, gv)
    return 1 - smoothstep(width * px * 0.5, width * px * 1.6, d)


def finish_outside_fringe(c, rng, inside, px_m, reach_m=0.45, tone=GRIT, op=0.75, wrap=False):
    """a thin dark grit/dust fringe just outside a hard edge (the contact line that makes a plinth read)."""
    d_out = cv2.distanceTransform((inside < 0.5).astype(np.uint8), cv2.DIST_L2, 5) * px_m
    n = fbm(rng, 30, 3, wrap=wrap)
    f = (1 - smoothstep(0.0, reach_m * (0.6 + 0.8 * n), d_out)) * (inside < 0.5) * op
    c["alb"] = c["alb"] * (1 - f[..., None]) + tone[None, None, :] * (0.75 + 0.5 * n)[..., None] * f[..., None]
    c["a"] = np.maximum(c["a"], f)
    return f


def cell_foundation_slab(rng, src, m):
    """plot slab: concrete with joints, raised kerb lip round the edge (chipped, gaps), soot inside, sand fingers."""
    c = new_cell()
    px = 1.0 / R
    px_m = m / R
    u, v = grid()
    e = 0.075                                         # slab edge inset
    d = rect_dist(u, v, e, 1 - e, e, 1 - e)           # negative inside
    # ragged slab edge: broken off in places, never a round blob
    edge_n = fbm(rng, 10, 4)
    chip = smoothstep(0.62, 0.78, edge_n) * 0.035
    d = d + chip
    inside = (d < 0).astype(np.float32)
    col, det = concrete_surface(rng, src, CONCRETE, soot=0.25)
    jm = joints(u, v, 3.0 / m, 3.0 / m, px, 2.2, offset=(e, e)) * inside
    col *= (1 - 0.45 * jm)[..., None]
    lipw = 0.28 / m
    lip = lip_profile(d, lipw, px)
    gaps = smoothstep(0.70, 0.74, fbm(rng, 7, 3))     # broken lip runs
    lip *= 1 - gaps
    col = col * (1 - lip[..., None]) + (KERB[None, None, :] * (0.9 + 0.35 * det)[..., None]) * lip[..., None]
    # sooty inner band where walls burned (a ring a little inside the lip) and dark centre
    ring = smoothstep(-0.16, -0.06, d) * (1 - smoothstep(-0.045, -0.02, d))
    centre = smoothstep(-0.12, -0.30, d)
    s = np.clip(0.55 * ring * fbm(rng, 12, 3) + 0.38 * centre * smoothstep(0.35, 0.9, fbm(rng, 4, 4)), 0, 0.7)
    col = col * (1 - s[..., None]) + SOOT[None, None, :] * s[..., None]
    # sand fingers blown over the slab from two sides
    sand = smoothstep(0.66, 0.84, fbm(rng, 6, 5) * 0.6 + 0.6 * smoothstep(0.30, 0.0, np.minimum(u, 1 - v)))
    col = col * (1 - sand[..., None] * 0.85) + SAND[None, None, :] * (sand * 0.85)[..., None]
    cr = cracks(rng, 34, (60, 300), (1, 3), mask=inside) * inside
    col *= (1 - 0.35 * cr)[..., None]
    c["alb"] = col
    c["h"] = (lip * 0.12 - cr * 0.015 - jm * 0.01 + det * 0.004) * inside
    c["a"] = inside * (1 - sand * 0.55)
    c["rough"] = 0.88 - 0.06 * lip + 0.07 * s
    c["mask"] = inside * (1 - sand)
    finish_outside_fringe(c, rng, inside, px_m, 0.5)
    return c


def cell_kerb_strip(rng, src, m):
    """plot edge running left-right: paving above, a kerb lip, the contact line and grit fading below. Seamless in U."""
    c = new_cell()
    px = 1.0 / R
    px_m = m / R
    u, v = grid()
    lip_v = 0.44
    edge = fbm(rng, 16, 3, wrap=True)
    dv = v - (lip_v + (edge - 0.5) * 0.006)                     # negative = slab side (above)
    col, det = concrete_surface(rng, src, CONCRETE, soot=0.3, wrap=True)
    # paving band behind the kerb: crisp, stepped at the 1.5 m joints (1 - 2.6 m deep), never a soft fade
    seg = np.floor(u * m / 1.5).astype(np.int32) % int(round(m / 1.5))
    depth_m = rng.choice([1.0, 1.5, 1.5, 2.0, 2.6], int(round(m / 1.5)))[seg]
    slab_top = (v > lip_v - depth_m / m).astype(np.float32)
    inside = (dv < 0).astype(np.float32) * slab_top
    jm = joints(u, v, 1.5 / m, 1.0, px, 2.0) * inside           # joints across the strip every 1.5 m
    jm = np.maximum(jm, (1 - smoothstep(1.0 * px, 2.5 * px, np.abs(v - (lip_v - 1.2 / m)))) * inside)
    col *= (1 - 0.4 * jm)[..., None]
    lipw = 0.30 / m
    lip = lip_profile(dv, lipw, px)
    blocks = joints(u, v, 1.0 / m, 1.0, px, 1.6) * lip            # kerbstones 1 m long
    gaps = smoothstep(0.72, 0.76, fbm(rng, 9, 2, wrap=True)) * lip
    lip = lip * (1 - gaps)
    col = col * (1 - lip[..., None]) + (KERB[None, None, :] * (0.88 + 0.35 * det)[..., None]) * lip[..., None]
    col *= (1 - 0.5 * blocks)[..., None]
    cr = cracks(rng, 16, (50, 220), (1, 2), mask=inside, wrap=True) * inside
    col *= (1 - 0.5 * cr)[..., None]
    sand = smoothstep(0.74, 0.88, fbm(rng, 8, 5, wrap=True)) * inside
    col = col * (1 - sand[..., None] * 0.8) + SAND[None, None, :] * (sand * 0.8)[..., None]
    c["alb"] = col
    c["h"] = (lip * 0.13 - cr * 0.012 - jm * 0.01 + det * 0.004) * inside
    c["a"] = inside * slab_top * (1 - sand * 0.5)
    c["mask"] = inside * (1 - sand)
    c["rough"] = 0.88 - 0.06 * lip
    # contact line and grit below the lip
    below = np.clip(dv, 0, None) * m                                # metres below the lip
    n = fbm(rng, 24, 3, wrap=True)
    line = (1 - smoothstep(0.0, 0.10 + 0.05 * n, below)) * (dv > 0)
    grit = (1 - smoothstep(0.0, 0.9 + 0.9 * n, below)) * (dv > 0) * 0.7
    sp, tone = specks(rng, 2.2, (1, 4), mask=grit)
    gcol = GRIT[None, None, :] * (0.7 + 0.6 * tone[..., None] * sp[..., None] + 0.3 * n[..., None])
    a_out = np.maximum(line * 0.9, np.maximum(grit * (0.5 + 0.5 * n), sp * grit * 1.2))
    a_out = np.clip(a_out, 0, 1)
    col2 = gcol * (1 - line[..., None]) + SOOT[None, None, :] * 1.5 * line[..., None]
    w = (dv > 0)[..., None]
    c["alb"] = np.where(w, col2, c["alb"])
    c["a"] = np.where(dv > 0, a_out, c["a"])
    c["h"] += sp * 0.01 * (dv > 0)
    c["rough"] = np.where(dv > 0, 0.94, c["rough"])
    return c


def cell_kerb_corner(rng, src, m):
    """L corner of a plot edge: slab = top-left quadrant, lip along its right and bottom sides; arms run out to the
    cell's right and bottom edges so kerb strips continue from them."""
    c = new_cell()
    px = 1.0 / R
    px_m = m / R
    u, v = grid()
    k = 0.44
    d = np.maximum(u - k, v - k)                                   # negative inside the quadrant
    d = d + (fbm(rng, 16, 3) - 0.5) * 0.006
    inside = (d < 0).astype(np.float32)
    col, det = concrete_surface(rng, src, CONCRETE, soot=0.3)
    jm = joints(u, v, 1.5 / m, 1.5 / m, px, 2.0, offset=(1 - k, 1 - k)) * inside
    col *= (1 - 0.4 * jm)[..., None]
    lipw = 0.30 / m
    lip = lip_profile(d, lipw, px)
    blocks = joints(u, v, 1.0 / m, 1.0 / m, px, 1.6, offset=(1 - k, 1 - k)) * lip
    col = col * (1 - lip[..., None]) + (KERB[None, None, :] * (0.88 + 0.35 * det)[..., None]) * lip[..., None]
    col *= (1 - 0.5 * blocks)[..., None]
    cr = cracks(rng, 10, (50, 200), (1, 2), mask=inside) * inside
    col *= (1 - 0.5 * cr)[..., None]
    band = rng.uniform(1.5, 2.4) / m
    fade = (d > -band).astype(np.float32)
    inside = inside * fade
    c["alb"] = col
    c["h"] = (lip * 0.13 - cr * 0.012 - jm * 0.01 + det * 0.004) * inside
    c["a"] = inside * fade
    c["mask"] = inside
    c["rough"] = 0.88 - 0.06 * lip
    dist_m = np.clip(d, 0, None) * m
    n = fbm(rng, 24, 3)
    line = (1 - smoothstep(0.0, 0.10 + 0.05 * n, dist_m)) * (d > 0)
    grit = (1 - smoothstep(0.0, 0.9 + 0.9 * n, dist_m)) * (d > 0) * 0.7
    sp, tone = specks(rng, 2.2, (1, 4), mask=grit)
    gcol = GRIT[None, None, :] * (0.7 + 0.6 * tone[..., None] * sp[..., None] + 0.3 * n[..., None])
    a_out = np.clip(np.maximum(line * 0.9, np.maximum(grit * (0.5 + 0.5 * n), sp * grit * 1.2)), 0, 1)
    col2 = gcol * (1 - line[..., None]) + SOOT[None, None, :] * 1.5 * line[..., None]
    c["alb"] = np.where((d > 0)[..., None], col2, c["alb"])
    c["a"] = np.where(d > 0, a_out, c["a"])
    c["rough"] = np.where(d > 0, 0.94, c["rough"])
    return c


def cell_paved_yard(rng, src, m):
    """yard paved with 0.8 m flags: sand in the joints, some flags missing or tilted, ragged straight-edged outline."""
    c = new_cell()
    px = 1.0 / R
    px_m = m / R
    u, v = grid()
    f = 0.8 / m
    iu, iv = np.floor(u / f), np.floor(v / f)
    cellid = (iu * 73856093 + iv * 19349663) % 1000 / 1000.0
    # outline: a rectangle whose edge follows whole flags (straight steps), eroded by noise at flag resolution
    flagn = cv2.resize(rng.random((int(1 / f) + 2, int(1 / f) + 2)).astype(np.float32), (R, R),
                       interpolation=cv2.INTER_NEAREST)
    d = rect_dist(u, v, 0.09, 0.91, 0.09, 0.91)
    keep = ((d + (flagn - 0.5) * 0.16) < 0).astype(np.float32)
    missing = (cellid > 0.94).astype(np.float32) * keep
    present = keep * (1 - missing)
    col, det = concrete_surface(rng, src, CONCRETE * 0.98)
    tone = 0.88 + 0.24 * cellid
    col *= tone[..., None]
    jm = joints(u, v, f, f, px, 2.6)
    sandj = jm * present
    col = col * (1 - sandj[..., None] * 0.8) + (GRIT * 0.55 + SAND * 0.25)[None, None, :] * (sandj * 0.8)[..., None]
    soot = smoothstep(0.55, 0.85, fbm(rng, 5, 5)) * 0.6
    col = col * (1 - soot[..., None]) + SOOT[None, None, :] * soot[..., None]
    cr = cracks(rng, 20, (30, 140), (1, 2), mask=present) * present
    col *= (1 - 0.5 * cr)[..., None]
    sandpatch = smoothstep(0.74, 0.88, fbm(rng, 7, 5)) * keep
    col = col * (1 - sandpatch[..., None]) + SAND[None, None, :] * sandpatch[..., None]
    # missing flags: a sunken sand bed with a dark rim
    mcol = SAND * 0.45 + GRIT * 0.35
    col = col * (1 - missing[..., None]) + mcol[None, None, :] * missing[..., None]
    tilt = (cellid * 7.0 % 1.0 - 0.5) * 0.02
    c["alb"] = col
    c["h"] = present * (0.03 + tilt * (u / f % 1.0 - 0.5) * 2) - jm * 0.012 * keep - missing * 0.03 - cr * 0.01
    c["a"] = present * (1 - sandpatch * 0.6) + missing * 0.85
    c["mask"] = present * (1 - sandpatch)
    c["rough"] = 0.9 - 0.04 * present
    finish_outside_fringe(c, rng, keep, px_m, 0.35, op=0.6)
    return c


def cell_wall_base_soot(rng, src, m):
    """soot and ash below a burnt wall: crisp at the wall line (image top band), streaks running away from it,
    grit and small concrete chunks near the wall. Seamless in U."""
    c = new_cell()
    px_m = m / R
    u, v = grid()
    wall_v = 0.30
    dv = v - wall_v                                                   # > 0 = in front of the wall
    n_line = fbm(rng, 20, 3, wrap=True)
    dv = dv + (n_line - 0.5) * 0.004
    front = (dv > 0).astype(np.float32)
    dist = np.clip(dv, 0, None) * m
    streak = fbm(rng, 40, 3, wrap=True)
    streak = cv2.resize(cv2.resize(streak, (R, 32), interpolation=cv2.INTER_AREA), (R, R),
                        interpolation=cv2.INTER_CUBIC)                # stretched along V: streaks
    reach = 1.2 + 2.6 * streak * fbm(rng, 3, 3, wrap=True)
    soot = (1 - smoothstep(0.0, reach, dist)) * front
    ash = (1 - smoothstep(0.0, reach * 1.5, dist)) * front * 0.6
    base = smoothstep(0.0, 0.06, dist) * front
    n2 = fbm(rng, 30, 4, wrap=True)
    col = (ASH[None, None, :] * (0.8 + 0.4 * n2[..., None])) * (1 - soot[..., None] * 0.9) + \
          SOOT[None, None, :] * (soot * 0.9)[..., None]
    near = (1 - smoothstep(0.0, 1.2, dist)) * front
    ch = chunks(rng, 70, (5, 16), mask=near)
    sp, tone = specks(rng, 4.0, (1, 3), mask=np.clip(near * 1.5 + ash * 0.5, 0, 1))
    pcol = CONCRETE_DARK[None, None, :] * (0.7 + 0.6 * tone[..., None])
    solid = np.clip(ch * 1.4, 0, 1)
    col = col * (1 - solid[..., None]) + pcol * solid[..., None]
    col = col * (1 - sp[..., None] * 0.7) + (GRIT * 1.3)[None, None, :] * (sp * 0.7)[..., None]
    a = np.clip(np.maximum(soot * 0.95, ash) * base + solid + sp * near, 0, 1) * front
    c["alb"] = col
    c["a"] = a
    c["h"] = (ch * 0.06 + sp * 0.01) * front
    c["mask"] = solid
    c["rough"] = np.full((R, R), 0.95, np.float32) - solid * 0.07
    return c


def cell_floor_plan(rng, src, m):
    """a building that is gone: broken footing lines of the outer walls and some rooms, a burnt floor slab with
    sand drifted in, rubble along the footings."""
    c = new_cell()
    px = 1.0 / R
    px_m = m / R
    u, v = grid()
    e = 0.10
    d = rect_dist(u, v, e, 1 - e, e, 1 - e)
    d = d + smoothstep(0.66, 0.8, fbm(rng, 9, 4)) * 0.03
    floor = (d < 0).astype(np.float32)
    col, det = concrete_surface(rng, src, CONCRETE * 0.92, soot=0.75)
    fw = 0.32 / m                                                  # footing width
    foot = (1 - smoothstep(fw * 0.5 - px, fw * 0.5 + px, np.abs(d + fw * 0.5)))
    # interior walls: two or three lines along whole-metre positions
    lines = []
    for _ in range(rng.integers(2, 4)):
        if rng.random() < 0.5:
            pos = rng.uniform(0.3, 0.7)
            seg = (rng.uniform(e, 0.4), rng.uniform(0.6, 1 - e))
            lines.append(("u", pos, seg))
        else:
            pos = rng.uniform(0.3, 0.7)
            seg = (rng.uniform(e, 0.4), rng.uniform(0.6, 1 - e))
            lines.append(("v", pos, seg))
    inner = np.zeros((R, R), np.float32)
    for ax, pos, (s0, s1) in lines:
        if ax == "u":
            inner = np.maximum(inner, (np.abs(u - pos) < fw * 0.35) * (v > s0) * (v < s1))
        else:
            inner = np.maximum(inner, (np.abs(v - pos) < fw * 0.35) * (u > s0) * (u < s1))
    inner = blur(inner.astype(np.float32), 1.0) * floor
    walls = np.clip(foot + inner, 0, 1)
    broken = smoothstep(0.62, 0.70, fbm(rng, 12, 3))
    walls *= 1 - broken
    col = col * (1 - walls[..., None]) + (KERB * 0.92)[None, None, :] * (0.85 + 0.35 * det)[..., None] * walls[..., None]
    # rubble along the footings, on both sides
    near = np.clip(1 - smoothstep(0.0, 0.05, np.abs(d)) + blur(inner, 8) * 2.0, 0, 1)
    ch = chunks(rng, 160, (4, 14), mask=near)
    sp, tone = specks(rng, 3.0, (1, 3), mask=near)
    solid = np.clip(ch * 1.3, 0, 1)
    col = col * (1 - solid[..., None]) + CONCRETE_DARK[None, None, :] * (0.8 + 0.5 * tone)[..., None] * solid[..., None]
    sand = smoothstep(0.60, 0.80, fbm(rng, 6, 5)) * floor
    col = col * (1 - sand[..., None] * 0.85) + SAND[None, None, :] * (sand * 0.85)[..., None]
    cr = cracks(rng, 18, (40, 200), (1, 2), mask=floor) * floor
    col *= (1 - 0.5 * cr)[..., None]
    c["alb"] = col
    c["h"] = walls * 0.18 + ch * 0.05 - cr * 0.01 + det * 0.004 * floor
    c["a"] = np.clip(floor * (1 - sand * 0.55) + walls + solid, 0, 1)
    c["mask"] = np.clip(walls + solid, 0, 1)
    c["rough"] = 0.9 - 0.05 * walls
    finish_outside_fringe(c, rng, np.clip(floor + walls, 0, 1), px_m, 0.6)
    return c


def cell_broken_slab(rng, src, m):
    """a slab cracked into plates (Voronoi), plates tilted and charred, a few gone (sand beneath)."""
    c = new_cell()
    px_m = m / R
    u, v = grid()
    pts = rng.uniform(0.12, 0.88, (26, 2))
    dmin = np.full((R, R), 9.0, np.float32)
    d2 = np.full((R, R), 9.0, np.float32)
    idx = np.zeros((R, R), np.int32)
    for i, (pu, pv) in enumerate(pts):
        dd = np.hypot(u - pu, (v - pv) * rng.uniform(0.8, 1.25))
        closer = dd < dmin
        d2 = np.where(closer, dmin, np.minimum(d2, dd))
        idx = np.where(closer, i, idx)
        dmin = np.minimum(dmin, dd)
    edge = d2 - dmin                                              # ~0 on plate borders
    gap = 1 - smoothstep(0.002, 0.006, edge)
    outline = rect_dist(u, v, 0.12, 0.88, 0.14, 0.86) + (fbm(rng, 5, 3) - 0.5) * 0.12
    plate_in = (outline < 0).astype(np.float32)
    # plates fully inside keep; plates straddling the outline are kept only if mostly inside
    rnd = rng.random(len(pts))
    gone = (rnd[idx] < 0.14).astype(np.float32)
    present = plate_in * (1 - gone) * (1 - gap)
    col, det = concrete_surface(rng, src, CONCRETE * 0.95)
    tilt_u = (rng.random(len(pts)) - 0.5)[idx] * 0.06
    tilt_v = (rng.random(len(pts)) - 0.5)[idx] * 0.06
    shade = 0.85 + 0.3 * rng.random(len(pts))[idx]
    col *= shade[..., None]
    char_c = rng.uniform(0.3, 0.7, 2)
    char = np.clip(1.15 - np.hypot(u - char_c[0], v - char_c[1]) * 2.2 + (fbm(rng, 8, 4) - 0.5) * 0.6, 0, 1)
    col = col * (1 - char[..., None] * 0.85) + SOOT[None, None, :] * (char * 0.85)[..., None]
    rust = smoothstep(0.75, 0.9, fbm(rng, 16, 3)) * 0.5
    col = col * (1 - rust[..., None]) + RUST[None, None, :] * rust[..., None]
    holes = plate_in * gone * (1 - gap)
    col = np.where(holes[..., None] > 0.5, (SAND * 0.5 + GRIT * 0.3)[None, None, :] * (0.85 + 0.3 * det[..., None]), col)
    gapcol = np.array([0.095, 0.080, 0.072])
    col = col * (1 - (gap * plate_in)[..., None]) + gapcol[None, None, :] * (gap * plate_in)[..., None]
    pu_ = pts[idx]
    hplate = 0.05 + tilt_u * (u - pu_[..., 0]) * m / 2 + tilt_v * (v - pu_[..., 1]) * m / 2
    c["alb"] = col
    c["h"] = present * np.clip(hplate, 0, 0.2) - gap * 0.02 * plate_in
    c["a"] = np.clip(present + holes * 0.8 + gap * plate_in * 0.9, 0, 1)
    c["mask"] = present
    c["rough"] = 0.88 + 0.06 * char
    finish_outside_fringe(c, rng, plate_in, px_m, 0.5)
    return c


def cell_grit_apron(rng, src, m):
    """dark grit, fine rubble and ash, densest at the top-left and thinning out: fades slab corners into sand."""
    c = new_cell()
    u, v = grid()
    base = np.clip(1.25 - np.hypot(u * 1.1, v * 1.0) * 1.15, 0, 1)
    n1 = fbm(rng, 5, 5)
    n2 = fbm(rng, 22, 4)
    dens = np.clip(base * (0.6 + 0.8 * n1) + 0.15 * (n2 - 0.5), 0, 1)
    # straight-ish drag streaks (vehicles, wind) cut through it
    streak = fbm(rng, 30, 2)
    streak = cv2.resize(cv2.resize(streak, (24, R), interpolation=cv2.INTER_AREA), (R, R), interpolation=cv2.INTER_CUBIC)
    M = cv2.getRotationMatrix2D((R / 2, R / 2), rng.uniform(25, 65), 1.15)
    streak = cv2.warpAffine(streak, M, (R, R), borderMode=cv2.BORDER_REFLECT)
    dens *= 0.75 + 0.35 * streak
    a = smoothstep(0.18, 0.62, dens)
    sp, tone = specks(rng, 3.5, (1, 4), mask=np.clip(dens * 1.3, 0, 1))
    ch = chunks(rng, 90, (4, 12), mask=np.clip((dens - 0.4) * 2, 0, 1))
    col = GRIT[None, None, :] * (0.8 + 0.35 * n2[..., None])
    ashm = smoothstep(0.5, 0.8, fbm(rng, 9, 4)) * 0.5
    col = col * (1 - ashm[..., None]) + ASH[None, None, :] * ashm[..., None]
    col = col * (1 - sp[..., None] * 0.6) + (CONCRETE_DARK * (0.55 + 0.6 * tone[..., None])) * (sp * 0.6)[..., None]
    solid = np.clip(ch * 1.3, 0, 1)
    col = col * (1 - solid[..., None]) + CONCRETE_DARK[None, None, :] * solid[..., None]
    c["alb"] = col
    c["a"] = np.clip(a * 0.9 + sp * dens + solid, 0, 1)
    c["h"] = sp * 0.012 + ch * 0.05
    c["mask"] = solid
    c["rough"] = np.full((R, R), 0.95, np.float32)
    return c


BUILDERS = {"FoundationSlab": cell_foundation_slab, "KerbStrip": cell_kerb_strip, "KerbCorner": cell_kerb_corner,
            "PavedYard": cell_paved_yard, "WallBaseSoot": cell_wall_base_soot, "FloorPlanTrace": cell_floor_plan,
            "BrokenBurntSlab": cell_broken_slab, "GritApron": cell_grit_apron}
STRIPS = ("KerbStrip", "WallBaseSoot")


# -------------------------------------------------------------------------------------------------- packing
def finish(c, m, strip):
    px_m = m / R
    h = c["h"]
    occ1 = np.clip(blur(h, 0.03 / px_m) - h, 0, None)
    occ2 = np.clip(blur(h, 0.12 / px_m) - h, 0, None)
    ao = 1.0 - np.clip(occ1 * 5.0 + occ2 * 1.6, 0, 0.55)
    col = np.clip(c["alb"] * ao[..., None], 0, 1)
    gy, gx = np.gradient(h / px_m)
    n = np.dstack([-gx, gy, np.ones_like(gx)])
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    a = np.clip(c["a"], 0, 1)
    yy, xx = np.mgrid[0:R, 0:R]
    ev = np.minimum(yy, R - 1 - yy).astype(np.float32)
    eu = np.minimum(xx, R - 1 - xx).astype(np.float32)
    # gutter so mips do not bleed into the neighbour cell; strips keep it thin left-right (they are laid end to end
    # with a small overlap)
    gu = smoothstep(0.004 * R, 0.010 * R, eu) if strip else smoothstep(0.012 * R, 0.028 * R, eu)
    a = a * gu * smoothstep(0.012 * R, 0.028 * R, ev)
    dead = a < 0.004
    col[dead] = GRIT
    n[dead] = (0, 0, 1)
    rough = np.clip(c["rough"], 0, 1)
    rough[dead] = 0.93
    o = OUT
    col_s = cv2.resize(col, (o, o), interpolation=cv2.INTER_AREA)
    a_s = cv2.resize(a, (o, o), interpolation=cv2.INTER_AREA)
    n_s = cv2.resize(n, (o, o), interpolation=cv2.INTER_AREA)
    n_s /= np.maximum(np.linalg.norm(n_s, axis=-1, keepdims=True), 1e-6)
    r_s = cv2.resize(rough, (o, o), interpolation=cv2.INTER_AREA)
    m_s = cv2.resize(np.clip(c["mask"], 0, 1), (o, o), interpolation=cv2.INTER_AREA)
    bco = np.dstack([col_s, a_s])
    nrs = np.dstack([n_s[..., 0] * 0.5 + 0.5, -n_s[..., 1] * 0.5 + 0.5, r_s, m_s])
    return bco, nrs, n_s


def lit(bco, n_s, ground):
    L = np.array([-0.45, 0.55, 0.70])
    L /= np.linalg.norm(L)
    lam = np.clip((n_s * L).sum(-1), 0, 1)
    lin = np.power(np.clip(bco[..., :3], 0, 1), 2.2) * (0.30 + 0.95 * lam)[..., None]
    g = np.power(ground, 2.2) * (0.30 + 0.95 * L[2])
    a = bco[..., 3:4]
    return np.power(np.clip(lin * a + g * (1 - a), 0, 1), 1 / 2.2)


def u8(x):
    return np.clip(np.round(x * 255.0), 0, 255).astype(np.uint8)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--src", default=SRC_DEFAULT)
    ap.add_argument("--sheets", default="AB")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    src = Src(args.src)
    for sheet in args.sheets:
        S = OUT * 2
        bco_at = np.zeros((S, S, 4), np.float32)
        nrs_at = np.zeros((S, S, 4), np.float32)
        bco_at[...] = (*GRIT, 0.0)
        nrs_at[...] = (0.5, 0.5, 0.93, 0.0)
        prev = np.zeros((S, S * 2, 3), np.float32)
        for ci, cell in enumerate(SHEETS[sheet]):
            rng = np.random.default_rng(800 + ci + (0 if sheet == "A" else 10))
            c = BUILDERS[cell["name"]](rng, src, cell["m"])
            bco, nrs, n_s = finish(c, cell["m"], cell["name"] in STRIPS)
            r, cc = ci // 2, ci % 2
            bco_at[r * OUT:(r + 1) * OUT, cc * OUT:(cc + 1) * OUT] = bco
            nrs_at[r * OUT:(r + 1) * OUT, cc * OUT:(cc + 1) * OUT] = nrs
            prev[r * OUT:(r + 1) * OUT, cc * OUT:(cc + 1) * OUT] = lit(bco, n_s, GROUND_CITY)
            prev[r * OUT:(r + 1) * OUT, S + cc * OUT:S + (cc + 1) * OUT] = lit(bco, n_s, GROUND_SAND)
            print("%s%d %-16s cover %.2f mean alb %.2f" % (sheet, ci, cell["name"], float((bco[..., 3] > 0.05).mean()),
                                                           float(bco[..., :3][bco[..., 3] > 0.5].mean())))
        name = "T_RTS_FootprintDecal_" + sheet
        cv2.imwrite(os.path.join(args.out, name + "_BCO.png"), cv2.cvtColor(u8(bco_at), cv2.COLOR_RGBA2BGRA))
        cv2.imwrite(os.path.join(args.out, name + "_NRS.png"), cv2.cvtColor(u8(nrs_at), cv2.COLOR_RGBA2BGRA))
        sh = cv2.cvtColor(u8(prev), cv2.COLOR_RGB2BGR)
        for ci, cell in enumerate(SHEETS[sheet]):
            r, cc = ci // 2, ci % 2
            for off in (0, S):
                org = (off + cc * OUT + 10, r * OUT + 26)
                cv2.putText(sh, "%s%d %s" % (sheet, ci, cell["name"]), org, cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 0, 0), 3,
                            cv2.LINE_AA)
                cv2.putText(sh, "%s%d %s" % (sheet, ci, cell["name"]), org, cv2.FONT_HERSHEY_SIMPLEX, 0.6,
                            (255, 255, 255), 1, cv2.LINE_AA)
        sh[:, S] = (30, 30, 30)
        cv2.imwrite(os.path.join(args.out, "preview_%s.png" % sheet), sh)
    print("wrote", args.out)


if __name__ == "__main__":
    main()
