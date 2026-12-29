"""Velbert village textures: three PBR sets (base colour, DirectX normal, ORM = occlusion, roughness, metallic). python vel_textures.py [house|props|rubble]
Writes V:/RR_Velbert/village/tex/T_VEL_{House,Props}_{BC,N,ORM}.png (2048), T_VEL_Rubble_* (1024) and sets.json for pbr_gate.py.
Heights are metres, so the normal map is the real relief (STRENGTH exaggerates it a little for the game camera).
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1] / 'BerlinMap' / 'ruinkit')]
import ruin_textures_gen as T  # noqa: E402
import vel_atlas as AT  # noqa: E402

N, F32, ss = T.N, T.F32, T.smoothstep
OUT = Path('V:/RR_Velbert/village/tex')
STRENGTH = {'House': 1.7, 'Props': 1.5, 'Rubble': 1.0, 'Camp': 1.3, 'Wood': 1.2}
SATURATION = {'House': .74, 'Props': .74, 'Rubble': .62, 'Camp': .80, 'Wood': .74}


def col(*c):
    return np.array(c, F32)


def mix(a, b, m):
    m = m[..., None]
    return a * (1 - m) + b * m


class Sheet:
    """The canvas of one set. Every painter returns (colour sRGB, height m, roughness, metallic) over the whole canvas or a crop of rows."""

    def __init__(self, bands, tile, seed):
        self.bands, self.tile, self.pxm = bands, tile, tile / N
        self.rng = np.random.default_rng(seed)
        self.bc, self.h = np.zeros((N, N, 3), F32), np.zeros((N, N), F32)
        self.r, self.m, self.cav = np.full((N, N), .8, F32), np.zeros((N, N), F32), np.ones((N, N), F32)

    def rows(self, name):
        a, b = self.bands[name]
        return slice(N - round(b / self.pxm), N - round(a / self.pxm))

    def grid(self, name):
        """x along U, f = metres above the lower end of the used part of the band, over the rows of the band."""
        rs = self.rows(name)
        x = T._XX[rs] * self.pxm
        f = (N - T._YY[rs] - .5) * self.pxm - self.bands[name][0] - AT.pad(name)
        return x.astype(F32), f.astype(F32), rs

    def n(self, rs, a, b, *k, **kw):
        """Noise in cycles per metre."""
        return T.fnoise(self.rng, max(1, a * self.tile), min(N * .45, b * self.tile), *k, **kw)[rs]

    def put(self, rs, c, h, r, m=0.0, cav=None):
        self.bc[rs], self.h[rs], self.r[rs], self.m[rs] = c, h, r, m
        if cav is not None:
            self.cav[rs] = cav

    def finish(self, name):
        d = self.pxm
        gx = (np.roll(self.h, -1, 1) - np.roll(self.h, 1, 1)) / (2 * d)
        gy = (np.roll(self.h, -1, 0) - np.roll(self.h, 1, 0)) / (2 * d)           # rows run down: +gy = rises towards the bottom of the picture
        nx, ny = -gx * STRENGTH[name], -gy * STRENGTH[name]                                   # DirectX: green points down the picture
        k = 1 / np.sqrt(nx * nx + ny * ny + 1)
        nrm = np.stack([nx * k, ny * k, k], -1) * .5 + .5
        wide = T.blur(self.h, .05 / d)
        ao = np.clip(1 - 9.0 * np.clip(wide - self.h, 0, None) / .05 * .05 * 6, .35, 1) * self.cav
        orm = np.stack([ao, np.clip(self.r, .08, .98), np.clip(self.m, 0, 1)], -1)
        grey = (self.bc @ col(.30, .59, .11))[..., None]
        self.bc = grey + (self.bc - grey) * SATURATION[name]                      # thirty winters: nothing keeps its full colour
        out = {}
        for key, a in (('BC', np.clip(self.bc, .012, 1)), ('N', nrm), ('ORM', orm)):
            im = Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))
            if name in ('Rubble', 'Camp', 'Wood'):
                im = im.resize((1024, 1024), Image.BOX)
            p = OUT / ('T_VEL_%s_%s.png' % (name, key))
            im.save(p)
            out[key] = str(p).replace('\\', '/')
        print(name, 'mean sRGB', self.bc.reshape(-1, 3).mean(0).round(3), flush=True)


# ------------------------------------------------------------------------------------------------------------------ slate
SLATES = np.array([(.335, .350, .366), (.262, .275, .292), (.398, .410, .420), (.372, .368, .358), (.448, .444, .428), (.345, .330, .340), (.352, .372, .345)], F32)


def slates(s, name, rows, width, p, curve, thick, moss, pattern=None, slipped=.03):
    """Old German slating: scales with one rounded corner, each one its own stone, thick lower edge that throws a shadow."""
    rng = s.rng
    x, f, rs = s.grid(name)
    c = AT.span(name) / rows
    k = int(round(s.tile / width))
    w = s.tile / k
    r = np.floor(f / c).astype(np.int32)
    lift = rng.uniform(-.10, .10, (64, k)).astype(F32) * c                       # hand-cut: lower edges do not line up exactly

    def cell(rr):
        xs = x + (rr % 2) * w / 2 + .35 * w * np.sin(rr * 12.9898)
        i = np.floor(xs / w).astype(np.int32) % k
        return i, np.mod(xs, w) / w
    i, u = cell(r)
    low = curve * c * np.clip((u - .35) / .65, 0, 1) ** 2.4 + lift[r % 64, i]
    vy = f - r * c
    under = vy < low
    r = np.where(under, r - 1, r)
    vy = np.where(under, vy + c, vy)
    i, u = cell(r)
    low = curve * c * np.clip((u - .35) / .65, 0, 1) ** 2.4 + lift[r % 64, i]
    q = (r % 64) * k + i
    kind = rng.choice(len(SLATES), 64 * k, p=p)
    base = SLATES[kind] * (.72 if pattern is None else .80) * rng.uniform(.78, 1.24, (64 * k, 1)).astype(F32)
    A = base[q]
    if pattern is not None:
        A = pattern(A, r, x, k, w, q, rng)
    d = vy - low                                                                  # distance above the slate's own lower edge
    side = np.minimum(u, 1 - u) * w
    gap = 1 - ss(.003, .012, side)
    edge = 1 - ss(.0, .020, d)
    grain = s.n(rs, 6, 60, .6, aniso=2.0, angle=np.pi / 2)
    tone = s.n(rs, .3, 3)
    A = A * (1 + .10 * grain + .10 * tone)[..., None]
    A = mix(A, A * 1.55 + .02, edge * (1 - gap) * .55)                            # chipped, pale lower edge
    A = mix(A, A * .34, np.maximum(gap * .85, (1 - ss(.0, .022, c - (vy - low))) * .7))
    H = thick * (1 - np.clip(d / c, 0, 1) * .85) - .5 * thick * gap + rng.uniform(-.35, .35, 64 * k).astype(F32)[q] * thick + .0007 * grain
    R = .52 + rng.uniform(-.13, .13, 64 * k).astype(F32)[q] + .05 * grain
    run = np.clip(s.n(rs, .4, 5, 1.0, aniso=5, angle=np.pi / 2), 0, 2)            # damp runs: darker, shinier
    A = A * (1 - .13 * run)[..., None]
    R = R - .11 * run
    lime = ss(1.1, 2.0, s.n(rs, .5, 9, .9, aniso=3, angle=np.pi / 2))
    A = mix(A, col(.55, .55, .53), .45 * lime)
    lich = ss(1.25, 1.9, s.n(rs, 1.5, 22, .55)) * ss(-.6, .8, s.n(rs, .2, 1.5))   # lichen crusts
    A = mix(A, col(.50, .51, .41), .75 * lich * (.4 + moss))
    ms = ss(1.35 - moss, 2.2 - moss, s.n(rs, .4, 60, .85)) * np.clip(.35 + 1.0 * edge + .8 * gap, 0, 1)
    A = mix(A, col(.235, .270, .125) * (1 + .2 * grain)[..., None], .90 * ms)
    H = H + .006 * ms + .0012 * lich
    R = np.where(ms > .3, .92, R + .25 * lich)
    out = rng.random(64 * k) < slipped                                            # missing slates: the boards behind
    hole = out[q] & (d > .0)
    A = np.where(hole[..., None], col(.150, .130, .110) * (1 + .15 * grain)[..., None], A)
    H = np.where(hole, H.min() - .001, H)
    R = np.where(hole, .9, R)
    s.put(rs, A, H, R, 0.0, np.where(hole, .55, 1 - .45 * gap))


def ornament(A, r, x, k, w, q, rng):
    """Light and rust-red slates laid as diamonds between two bands, as on the houses between Velbert and Langenberg."""
    period = 1.6
    u = np.mod(x, period) / period - .5
    y = (r + .5) / AT.COURSES['pattern'] - .5
    dia = np.abs(u) * 2 + np.abs(y) * 2.35
    cells = np.round(dia * 4) / 4
    pale, red = col(.50, .515, .50), col(.385, .275, .235)
    j = rng.uniform(.84, 1.12, 64 * k).astype(F32)[q][..., None]
    lost = (rng.random(64 * k) < .16)[q]                                          # repaired with plain slates
    a = ((cells > .55) & (cells < .95) & ~lost)[..., None]
    b = ((cells <= .30) & ~lost)[..., None]
    band = (((r == 0) | (r == AT.COURSES['pattern'] - 1)) & ~lost)[..., None]
    A = np.where(a | band, pale * j, A)
    return np.where(b, red * j, A)


# ------------------------------------------------------------------------------------------------------------------ house bands
def plaster(s):
    x, f, rs = s.grid('plaster')
    fine, mid, big = s.n(rs, 20, 60, .4), s.n(rs, 2, 16), s.n(rs, .2, 2)
    A = np.broadcast_to(col(.655, .635, .580), x.shape + (3,)) * (1 + .05 * mid + .07 * big + .03 * fine)[..., None]
    old = ss(.2, 1.2, s.n(rs, .4, 5, .9))
    A = mix(A, col(.560, .500, .390), .65 * old)                                  # older ochre coat shows through the lime
    run = np.clip(s.n(rs, .8, 9, 1.0, aniso=5, angle=np.pi / 2), 0, 2)
    A = A * (1 - .24 * run)[..., None] * (1 - .12 * np.clip(s.n(rs, .3, 2), 0, 2))[..., None]
    alg = ss(.9, 1.9, s.n(rs, .4, 7, .8, aniso=2, angle=np.pi / 2))
    A = mix(A, col(.330, .355, .235), .55 * alg)
    crack = 1 - ss(0, .05, np.abs(s.n(rs, .8, 6, 1.1)))
    A = A * (1 - .38 * crack * ss(-.2, .8, s.n(rs, .4, 2)))[..., None]
    offn = s.n(rs, .5, 40, 1.15)
    off = ss(1.22, 1.30, offn)                                    # plaster gone: wattle and brown clay
    y = np.mod(f, .055)
    lath = 1 - ss(.012, .020, np.abs(y - .027))
    clay = col(.370, .285, .195) * (1 + .13 * mid)[..., None]
    A = mix(A, mix(clay, col(.330, .275, .205) * (1 + .2 * fine)[..., None], lath * .85), off)
    A = mix(A, col(.72, .70, .65), .6 * ss(1.02, 1.2, offn) * (1 - off))                # fresh lime edge round the hole
    H = .0022 * mid + .0028 * big + .0007 * fine - .003 * crack - off * (.018 - .008 * lath)
    s.put(rs, A, H, .86 + .05 * mid - .12 * np.clip(run, 0, 1) * (1 - off), 0.0, 1 - .3 * off * (1 - lath))


def room(s):
    x, f, rs = s.grid('room')
    k = (np.mod(x, 16) / 4).astype(np.int32)
    wash = np.array([(.430, .480, .400), (.470, .525, .560), (.560, .440, .370), (.560, .530, .450)], F32)
    A = wash[k] * (1 + .06 * s.n(rs, 2, 20))[..., None]
    fl = (np.mod(x, .16) - .08) ** 2 + (np.mod(f + .08 * (np.floor(x / .16) % 2), .16) - .08) ** 2 < .0011        # stencilled roses
    A = np.where((fl & (k != 1))[..., None], A * .66, A)
    A = np.where(((np.mod(x, .24) < .035) & (k == 1))[..., None], A * .80, A)
    torn = ss(.35, .50, s.n(rs, .4, 36, 1.2, aniso=1.8, angle=np.pi / 2))
    A = mix(A, col(.560, .515, .430) * (1 + .07 * s.n(rs, 2, 40))[..., None], torn)
    deep = ss(1.25, 1.33, s.n(rs, .5, 40, 1.2))
    A = mix(A, col(.335, .255, .180) * (1 + .15 * s.n(rs, 8, 50))[..., None], deep)
    mould = ss(.5, 1.7, s.n(rs, .8, 20, .6))
    A = mix(A, col(.165, .175, .140), .45 * mould)
    run = np.clip(s.n(rs, .8, 8, 1, aniso=5, angle=np.pi / 2), 0, 2)
    s.put(rs, A * (1 - .20 * run)[..., None], -.003 * torn - .014 * deep + .001 * s.n(rs, 6, 60), .84 + .04 * s.n(rs, 2, 20), 0.0, 1 - .25 * deep)


def plank_field(s, rs, across, along, step, palette, seedn, joint=1.6, gap_w=.006):
    """Boards side by side: `across` counts the boards, `along` runs with the grain."""
    rng = s.rng
    i = np.floor(across / step).astype(np.int32)
    v = across - i * step
    j = np.floor(along / joint + (i * .382) % 1).astype(np.int32)
    q = (i * 7 + j * 131) % 512
    tone = palette[rng.choice(len(palette), 512)] * rng.uniform(.78, 1.22, (512, 1)).astype(F32)
    ang = 0.0 if along.shape == across.shape and np.ptp(along[0]) > np.ptp(along[:, 0]) else np.pi / 2
    grain = s.n(rs, 1.5, 60, .55, aniso=11, angle=ang)
    A = tone[q] * (1 + .17 * grain)[..., None]
    e = np.minimum(v, step - v)
    gap = 1 - ss(gap_w * .5, gap_w * 1.6, e)
    bj = np.mod(along / joint + (i * .382) % 1, 1) * joint
    gap = np.maximum(gap, 1 - ss(.004, .011, np.minimum(bj, joint - bj)))
    cup = rng.uniform(-1, 1, 512).astype(F32)[q] * (v / step - .5)
    H = .0055 * cup + .0016 * grain - .013 * gap + rng.uniform(-.003, .003, 512).astype(F32)[q]
    nail = ((np.abs(v - step * .25) < .008) | (np.abs(v - step * .75) < .008)) & (np.minimum(bj, joint - bj) > .02) & (np.minimum(bj, joint - bj) < .045)
    A = np.where(nail[..., None], col(.24, .13, .08), A)
    return A, H, gap, grain, q


GREYWOOD = np.array([(.400, .375, .335), (.330, .300, .260), (.455, .435, .395), (.290, .235, .180), (.375, .315, .235)], F32)


def boards(s):
    x, f, rs = s.grid('boards')
    A, H, gap, g, q = plank_field(s, rs, x, f, .2, GREYWOOD, 1, joint=1.5)
    tar = ss(-.1, .9, s.n(rs, .4, 14, .8, aniso=6, angle=np.pi / 2) - .25)        # black tar paint, worn off in strips
    A = mix(A, col(.115, .108, .102) * (1 + .15 * g)[..., None], .82 * tar)
    new = (s.rng.random(512) < .07)[q]
    A = np.where(new[..., None], col(.545, .430, .285) * (1 + .13 * g)[..., None], A)
    moss = ss(.9, 1.8, s.n(rs, .5, 60, .85)) * ss(.9, .1, f)
    A = mix(A, col(.225, .265, .125), .75 * moss)
    A = mix(A, A * .22, gap)
    batten = 1 - ss(.018, .026, np.abs(np.mod(x + .1, .2) - .1 + .1 - .1))
    H = H + .014 * batten * 0 + .003 * moss
    s.put(rs, A, H, np.where(tar > .5, .50, .84) + .05 * g, 0.0, 1 - .6 * gap)


def timber(s):
    x, f, rs = s.grid('timber')
    A, H, gap, g, q = plank_field(s, rs, f, x, AT.span('timber') / 4, np.array([(.175, .150, .130), (.205, .180, .155), (.150, .130, .118)], F32), 2, joint=5.3, gap_w=.004)
    worn = ss(.35, 1.2, s.n(rs, .6, 24, .7, aniso=8) + .12 * np.floor(f / (AT.span('timber') / 4)))
    A = mix(A, col(.415, .370, .305) * (1 + .20 * g)[..., None], .85 * worn)      # black paint gone, silver oak
    check = 1 - ss(0, .09, np.abs(s.n(rs, 1.0, 14, .9, aniso=14)))
    A = A * (1 - .45 * check * ss(0, 1, s.n(rs, .5, 4)))[..., None]
    peg = (np.mod(x, .8) - .4) ** 2 + (np.mod(f, AT.span('timber') / 4) - .17 / 2) ** 2 < .00016
    A = np.where(peg[..., None], col(.45, .36, .25), A)
    H = H - .006 * check + .004 * peg - .003 * worn
    s.put(rs, mix(A, A * .4, gap), H, .72 + .14 * worn + .04 * g, 0.0, 1 - .35 * check)


def white(s):
    x, f, rs = s.grid('white')
    g = s.n(rs, 2, 60, .55, aniso=10)
    A = np.broadcast_to(col(.800, .790, .735), x.shape + (3,)) * (1 + .05 * s.n(rs, 1, 12))[..., None]
    flake = ss(.62, .74, s.n(rs, 1.5, 40, .7, aniso=3.5))
    A = mix(A, col(.360, .315, .255) * (1 + .22 * g)[..., None], flake)
    A = mix(A, col(.330, .335, .260), .5 * ss(.6, 1.8, s.n(rs, 1, 14)))
    s.put(rs, A, .0016 * (1 - flake) + .0016 * g, np.where(flake > .5, .86, .46), 0.0)


def green(s):
    x, f, rs = s.grid('green')
    w, sp = .5, AT.span('green')
    k = np.floor(x / w).astype(np.int32) % 32
    u = np.mod(x, w)
    tone = np.array([(.225, .400, .285), (.270, .440, .335), (.200, .350, .265), (.305, .430, .290)], F32)[s.rng.choice(4, 32)] * s.rng.uniform(.85, 1.15, (32, 1)).astype(F32)
    rail = (np.minimum(u, w - u) < .06) | (np.minimum(f, sp - f) < .055) | (np.abs(f - sp / 2) < .028)
    slat = np.mod(f, .035) / .035
    g = s.n(rs, 2, 60, .55, aniso=6, angle=np.pi / 2)
    A = tone[k] * (1 + .07 * s.n(rs, 1, 12))[..., None]
    A = np.where(rail[..., None], A, A * (.55 + .60 * slat)[..., None])
    flake = ss(.45, .56, s.n(rs, 1.2, 40, .75, aniso=2.5, angle=np.pi / 2) + .25 * (1 - f / sp))
    A = mix(A, col(.375, .330, .265) * (1 + .2 * g)[..., None], flake)
    under = ss(.30, .40, s.n(rs, 1.2, 40, .75)) * (1 - flake)
    A = mix(A, col(.480, .500, .430), .35 * under)                                # pale primer
    H = np.where(rail, .012, .010 * slat - .002) - .0012 * flake
    s.put(rs, A, H, np.where(flake > .5, .87, .50) + .03 * g, 0.0, np.where(rail, 1, .62 + .38 * slat))


def masonry(s, name, sizes, palette, joint_c, bump, joint, course=None, seed_moss=.5):
    """Quarry stone: rows of unequal stones, warped so that no joint is straight."""
    rng = s.rng
    x, f, rs = s.grid(name)
    sp = AT.span(name)
    hs = np.array(sizes, F32)
    hs = hs / hs.sum() * sp
    top = np.concatenate([[0], np.cumsum(hs)])
    wx, wy = .022 * s.n(rs, 1.5, 7), .016 * s.n(rs, 1.5, 7)
    fy = np.clip(f + wy, 0, sp - 1e-4)
    r = np.clip(np.searchsorted(top[1:], fy, side='right'), 0, len(hs) - 1)
    v = np.minimum(fy - top[r], top[r + 1] - fy)
    A, H = np.zeros(x.shape + (3,), F32), np.zeros(x.shape, F32)
    e, q = np.zeros(x.shape, F32), np.zeros(x.shape, np.int32)
    for i, h in enumerate(hs):
        cuts, p = [0.0], 0.0
        while p < s.tile - .3:
            p += float(h) * rng.uniform(1.1, 2.7)
            cuts.append(min(p, s.tile))
        cuts = np.array(cuts, F32) / cuts[-1] * s.tile
        xs = np.mod(x + wx + i * .37, s.tile - 1e-3)
        j = np.clip(np.searchsorted(cuts[1:], xs, side='right'), 0, len(cuts) - 2)
        u = np.minimum(xs - cuts[j], cuts[j + 1] - xs)
        m = r == i
        e[m], q[m] = np.minimum(u, v)[m], (i * 97 + j)[m] % 1024
    c = palette[rng.choice(len(palette), 1024)] * rng.uniform(.80, 1.20, (1024, 1)).astype(F32)
    g, mid = s.n(rs, 8, 60, .5), s.n(rs, 1, 9)
    A = c[q] * (1 + .10 * g + .10 * mid)[..., None]
    j = 1 - ss(joint * .5, joint * 1.5, e + .004 * mid)
    A = mix(A, joint_c * (1 + .1 * g)[..., None], j)
    dome = np.clip(e / .05, 0, 1) ** .5
    H = bump * dome + rng.uniform(-.4, .4, 1024).astype(F32)[q] * bump * (1 - j) + .0022 * g + .003 * mid - bump * .6 * j
    ms = ss(1.0 - seed_moss, 1.9 - seed_moss, s.n(rs, .4, 60, .85)) * np.clip(.35 + j, 0, 1)
    A = mix(A, col(.230, .270, .120) * (1 + .2 * g)[..., None], .85 * ms)
    A = A * (1 - .22 * np.clip(s.n(rs, .3, 4, 1, aniso=4, angle=np.pi / 2), 0, 2))[..., None]
    lich = ss(1.4, 1.9, s.n(rs, 2, 24, .5))
    A = mix(A, col(.585, .575, .470), .7 * lich * (1 - j))
    s.put(rs, A, H + .004 * ms, .82 + .06 * g + .08 * ms - .10 * np.clip(mid, 0, 1), 0.0, 1 - .55 * j)


SANDSTONE = np.array([(.470, .405, .300), (.400, .355, .285), (.520, .440, .310), (.345, .325, .290), (.430, .330, .235)], F32)
DARKSTONE = np.array([(.355, .345, .315), (.420, .380, .310), (.290, .295, .290), (.460, .415, .335), (.250, .262, .275)], F32)


def brick(s):
    x, f, rs = s.grid('brick')
    rng, rows = s.rng, AT.COURSES['brick']
    c, L = AT.span('brick') / rows, 16 / 62
    r = np.floor(f / c).astype(np.int32)
    xs = x + (r % 2) * L / 2
    i = np.floor(xs / L).astype(np.int32) % 62
    vy, ux = f - r * c, np.mod(xs, L)
    q = (r % 16) * 62 + i
    pal = np.array([(.455, .270, .195), (.395, .225, .170), (.500, .315, .225), (.290, .190, .160), (.445, .335, .260)], F32)
    g = s.n(rs, 6, 60, .5)
    A = pal[rng.choice(5, 1024)][q] * rng.uniform(.82, 1.18, (1024, 1)).astype(F32)[q] * (1 + .08 * g)[..., None]
    j = 1 - ss(.004, .013, np.minimum(np.minimum(vy, c - vy), np.minimum(ux, L - ux)) + .002 * g)
    A = mix(A, col(.480, .450, .390), .85 * j)
    A = mix(A, col(.600, .580, .530), .55 * ss(.9, 1.7, s.n(rs, .5, 40, 1.0)))
    A = A * (1 - .32 * np.clip(s.n(rs, .3, 40, 1.1, aniso=2, angle=np.pi / 2), 0, 1.6))[..., None]
    A = mix(A, col(.225, .265, .125), .6 * ss(1.1, 1.9, s.n(rs, .5, 60, .85)))
    s.put(rs, A, rng.uniform(-.002, .003, 1024).astype(F32)[q] - .008 * j + .0012 * g, .84 + .05 * g, 0.0, 1 - .4 * j)


def metal_band(s, name, paint=None, bare=(.52, .52, .50), rust_at=.2, bare_at=1.0, ribs=0.0, dark=(.215, .120, .075)):
    """Steel: optional paint over primer over rust, bare metal only at worn places. Metallic follows the bare metal."""
    x, f, rs = s.grid(name)
    g, mid, big = s.n(rs, 10, 90, .4), s.n(rs, 1.2, 14), s.n(rs, .3, 4)
    rust = np.broadcast_to(col(.355, .195, .110), x.shape + (3,)) * (1 + .16 * g + .16 * mid)[..., None]
    rust = mix(rust, col(*dark), .7 * ss(-.2, 1.2, big))
    rust = mix(rust, col(.500, .300, .150), .5 * ss(.9, 1.8, s.n(rs, 2, 24)))
    H = .0014 * mid + .0011 * g
    R, M = .84 + .06 * mid, np.zeros(x.shape, F32)
    run = s.n(rs, 1, 26, .8, aniso=3, angle=np.pi / 2)
    if paint is not None:
        edge = mid * .55 + run * .8
        keep = 1 - ss(rust_at, rust_at + .10, edge)
        prim = (1 - ss(rust_at + .10, rust_at + .32, edge)) * (1 - keep)
        P = np.broadcast_to(col(*paint), x.shape + (3,)) * (1 + .06 * mid + .10 * big)[..., None]
        P = mix(P, col(.34, .22, .15), .45 * ss(.5, 1.8, run) * keep)
        A = mix(mix(rust, col(.400, .215, .140), prim), P, keep)
        H = H * (1 - keep) + keep * .0024
        R = R * (1 - keep) + keep * (.44 + .06 * mid)
    else:
        A = rust
    b = ss(bare_at, bare_at + .12, s.n(rs, .6, 22, 1.05, aniso=2.2) + .08 * g)
    A = mix(A, col(*bare) * (1 + .10 * g)[..., None], b)
    M = b
    R = R * (1 - b) + b * (.34 + .07 * mid)
    if ribs:
        H = H + .009 * (1 - np.cos(2 * np.pi * x / ribs))
        A = A * (.84 + .16 * (.5 - .5 * np.cos(2 * np.pi * x / ribs)))[..., None]
    s.put(rs, A, H, R, M)


def zinc(s):
    x, f, rs = s.grid('zinc')
    g, mid = s.n(rs, 10, 60, .4), s.n(rs, 1, 14)
    A = np.broadcast_to(col(.500, .515, .520), x.shape + (3,)) * (1 + .09 * mid + .05 * g)[..., None]
    M, R = np.full(x.shape, .92, F32), .42 + .08 * mid
    ox = ss(.75, 1.2, s.n(rs, .8, 18, .8, aniso=2, angle=np.pi / 2))                 # white bloom and dirt: no longer metal
    A = mix(A, col(.560, .565, .540), .8 * ox)
    dirt = ss(1.0, 1.6, s.n(rs, .5, 40, 1.0))
    A = mix(A, col(.225, .215, .185), .85 * dirt)
    k = np.maximum(ox, dirt)
    seam = 1 - ss(.006, .016, np.abs(np.mod(x, 1.0) - .5))
    s.put(rs, A * (1 - .4 * seam)[..., None], .006 * seam + .0015 * mid, R + .38 * k, M * (1 - .95 * k), 1 - .2 * seam)


def house():
    s = Sheet(AT.HOUSE, AT.HOUSE_TILE, 1976)
    zinc(s)
    metal_band(s, 'iron', bare_at=.35, bare=(.50, .49, .47))
    white(s), green(s), timber(s), brick(s)
    masonry(s, 'stone', (.19, .13, .22, .15, .20, .14), SANDSTONE, col(.375, .345, .285), .020, .012)
    boards(s), room(s), plaster(s)
    slates(s, 'pattern', 8, .21, (.30, .22, .20, .12, .08, .04, .04), .30, .008, .20, ornament, .015)
    slates(s, 'roof', 12, .24, (.24, .20, .20, .13, .09, .07, .07), .34, .011, .62, None, .022)
    slates(s, 'slate', 12, .20, (.29, .25, .20, .10, .07, .05, .04), .34, .008, .28, None, .018)
    s.finish('House')


# ------------------------------------------------------------------------------------------------------------------ props
def font(size, bold=True):
    for name in ('bahnschrift.ttf', 'arialbd.ttf' if bold else 'arial.ttf'):
        try:
            return ImageFont.truetype('C:/Windows/Fonts/' + name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def fit(d, text, w, size):
    while d.textlength(text, font=font(size)) > w and size > 10:
        size -= 2
    return font(size)


def signs(s):
    """Enamel and painted boards. Drawn at 256 px/m, then aged: chips to black iron with a rust halo, dirt runs, faded colour."""
    x, f, rs = s.grid('signs')
    H, W = x.shape
    im = Image.new('RGB', (W, H), (60, 58, 52))
    d = ImageDraw.Draw(im)
    px = 1 / s.pxm

    def box(key):
        u0, v0, u1, v1 = AT.SIGNS[key]
        return [round(u0 * px), round(H - v1 * px), round(u1 * px) - 1, round(H - v0 * px) - 1]

    def text(key, lines, fg, bg, rim=None, size=88, y=None):
        b = box(key)
        d.rectangle(b, fill=bg)
        if rim:
            d.rectangle([b[0] + 7, b[1] + 7, b[2] - 7, b[3] - 7], outline=rim, width=6)
        n = len(lines)
        for i, t in enumerate(lines):
            fo = fit(d, t, b[2] - b[0] - 48, size)
            cy = b[1] + (b[3] - b[1]) * (i + .5) / n if y is None else b[1] + (b[3] - b[1]) * y[i]
            d.text(((b[0] + b[2]) / 2, cy), t, font=fo, fill=fg, anchor='mm')
        return b
    yel, blk, wht = (205, 165, 50), (24, 24, 24), (205, 200, 182)
    text('velbert', ['Velbert  4 km'], blk, yel, blk)
    text('langenberg', ['Langenberg  3 km'], blk, yel, blk)
    text('kupferdreh', ['Kupferdreh  7 km'], blk, yel, blk)
    text('inn', ['Gasthof Deilbach'], (196, 160, 74), (36, 62, 44), (170, 132, 60), 76)
    b = text('stop', [], blk, (150, 146, 130))
    m, q = ((b[0] + b[2]) / 2, (b[1] + b[3]) / 2), 116
    d.ellipse([m[0] - q, m[1] - q, m[0] + q, m[1] + q], fill=yel, outline=(30, 92, 52), width=20)
    d.text(m, 'H', font=font(170), fill=(30, 92, 52), anchor='mm')
    b = text('voltage', ['Hochspannung', 'Lebensgefahr'], (150, 30, 22), wht, (150, 30, 22), 40, (.76, .89))
    c = (b[0] + b[2]) / 2
    d.polygon([(c + 14, b[1] + 24), (c - 34, b[1] + 100), (c - 4, b[1] + 100), (c - 22, b[1] + 168), (c + 34, b[1] + 84), (c + 4, b[1] + 84)], fill=(150, 30, 22))
    text('mile', ['VELBERT', '4,2', '1864'], (52, 48, 40), (150, 142, 122), None, 74, (.24, .52, .80))
    b = text('timetable', ['Velbert - Kupferdreh'], blk, wht, blk, 26, (.10,))
    for i in range(9):
        d.line([b[0] + 22, b[1] + 48 + i * 22, b[2] - 22, b[1] + 48 + i * 22], fill=(110, 106, 96), width=2)
        for j in range(5):
            d.text((b[0] + 46 + j * 42, b[1] + 59 + i * 22), '%d.%02d' % (5 + i * 2, (7 + j * 12 + i * 5) % 60), font=font(15), fill=blk, anchor='mm')
    text('sender', ['Sender', 'Langenberg', 'Betreten', 'verboten'], wht, (28, 52, 92), wht, 44)
    text('cross', ['WANDERER', 'STEH STILL', '1847'], (60, 54, 44), (164, 156, 134), None, 40)
    text('street', ['Deilbachtal'], wht, (30, 56, 104), wht, 40)
    text('back', [], blk, (64, 62, 58))
    A = np.asarray(im, F32) / 255
    g, mid = s.n(rs, 10, 60, .5), s.n(rs, 2, 14)
    A = A * (1 + .05 * mid)[..., None]
    ix, iy = np.mod(x, 1.0), np.mod(f + AT.pad('signs'), 1.0)
    rim_d = np.minimum(np.minimum(np.mod(x, 1), 1 - np.mod(x, 1)), np.minimum(iy, 1 - iy))
    chip_n = s.n(rs, 1.8, 26, .75) + .5 * (1 - ss(0, .10, rim_d))
    halo, chip = ss(1.05, 1.6, chip_n), ss(1.45, 1.55, chip_n)
    A = mix(A, col(.395, .230, .120), .70 * halo)
    A = mix(A, col(.150, .100, .078) * (1 + .3 * g)[..., None], chip)
    run = np.clip(s.n(rs, 2, 20, .9, aniso=5, angle=np.pi / 2), 0, 2)
    A = A * (1 - .22 * run)[..., None]
    A = mix(A, col(.300, .315, .215), .35 * ss(.7, 1.8, s.n(rs, 1, 9)))
    bare = ss(1.95, 2.10, chip_n)
    A = mix(A, col(.50, .49, .47), bare)
    del ix
    s.put(rs, A, .0022 * (1 - chip) + .0004 * g, np.where(chip > .5, .82, .30 + .30 * halo) + .05 * mid, bare)


def plank(s):
    x, f, rs = s.grid('plank')
    A, H, gap, g, q = plank_field(s, rs, f, x, AT.span('plank') / 4, GREYWOOD, 3, joint=2.0)
    knot = ss(1.7, 2.1, s.n(rs, 4, 12, .5, aniso=2))
    A = A * (1 - .5 * knot)[..., None]
    A = mix(A, col(.225, .265, .120), .8 * ss(1.0, 1.8, s.n(rs, .8, 60, .85)))
    A = mix(A, col(.165, .155, .140), .5 * ss(.4, 1.8, s.n(rs, .5, 40, 1.1)))
    s.put(rs, mix(A, A * .25, gap), H, .84 + .05 * g, 0.0, 1 - .5 * gap)


def log(s):
    x, f, rs = s.grid('log')
    ridge = np.abs(s.n(rs, 2, 18, .8, aniso=5))
    g = s.n(rs, 6, 90, .5, aniso=8)
    A = mix(np.broadcast_to(col(.300, .255, .205), x.shape + (3,)), col(.150, .125, .105), 1 - ss(0, .7, ridge)) * (1 + .14 * g)[..., None]
    bare = ss(.4, .55, s.n(rs, .5, 7, .9, aniso=3))                                # bark gone, silver wood
    A = mix(A, col(.450, .410, .345) * (1 + .20 * g)[..., None], bare)
    A = mix(A, col(.115, .100, .090), .75 * ss(.6, 1.7, s.n(rs, .4, 40, 1.1)))           # old creosote
    A = mix(A, col(.245, .290, .130), .8 * ss(1.0, 1.8, s.n(rs, .8, 60, .85)))
    s.put(rs, A, .012 * np.clip(ridge, 0, 1.4) * (1 - bare) + .0022 * g, .85 + .05 * g, 0.0, .65 + .35 * ss(0, .5, ridge + bare))


def hay(s):
    x, f, rs = s.grid('hay')
    a, b, c = s.n(rs, 4, 110, .25, aniso=9), s.n(rs, 4, 110, .25, aniso=9, angle=.7), s.n(rs, 4, 110, .25, aniso=9, angle=-.6)
    h = np.maximum(np.maximum(a, b), c)
    A = mix(np.broadcast_to(col(.190, .150, .090), x.shape + (3,)), col(.560, .470, .270), ss(-.1, 2.2, h))
    A = mix(A, col(.330, .310, .240), .75 * ss(-.2, 1.6, s.n(rs, .5, 40, 1.0)))           # grey rotten hay of many winters
    A = mix(A, col(.200, .230, .110), .6 * ss(.9, 1.8, s.n(rs, .8, 60)))
    s.put(rs, A, .007 * h, .93 + .03 * a, 0.0, .5 + .5 * ss(-.2, 1.2, h))


def concrete(s):
    x, f, rs = s.grid('concrete')
    g, mid = s.n(rs, 10, 100, .4), s.n(rs, 1, 12)
    A = np.broadcast_to(col(.440, .430, .400), x.shape + (3,)) * (1 + .05 * g + .08 * mid)[..., None]
    b = np.mod(f, AT.span('concrete') / 4)
    seam = 1 - ss(.003, .010, b)
    A = A * (1 - .3 * seam)[..., None]
    A = A * (1 - .30 * np.clip(s.n(rs, .8, 9, 1, aniso=5, angle=np.pi / 2), 0, 2))[..., None]
    spall = ss(1.4, 1.46, s.n(rs, .8, 50, 1.15))
    A = mix(A, col(.360, .310, .240) * (1 + .2 * mid)[..., None], spall)
    rebar = spall * (np.abs(np.mod(f, .16) - .08) < .010)
    A = mix(A, col(.330, .165, .085), rebar)
    A = mix(A, col(.390, .235, .130), .55 * ss(1.1, 2.0, s.n(rs, 1, 12, 1, aniso=6, angle=np.pi / 2)))
    A = mix(A, col(.225, .260, .125), .8 * ss(1.0, 1.8, s.n(rs, .6, 60, .85)))
    s.put(rs, A, .002 * mid + .001 * g + .004 * seam - .016 * spall + .012 * rebar, .85 + .05 * g, 0.0, 1 - .3 * spall)


def ceramic(s, name, c, dirt_c):
    x, f, rs = s.grid(name)
    mid = s.n(rs, 1, 20)
    A = np.broadcast_to(col(*c), x.shape + (3,)) * (1 + .06 * mid)[..., None]
    dirt = ss(.1, 1.3, s.n(rs, 1, 26, .8))
    A = mix(A, col(*dirt_c), .75 * dirt)
    craze = 1 - ss(0, .06, np.abs(s.n(rs, 3, 26, .9)))
    A = A * (1 - .4 * craze)[..., None]
    s.put(rs, A, -.0012 * craze + .001 * mid + .004 * np.cos(2 * np.pi * f / .04), .16 + .55 * dirt, 0.0)


def glass(s):
    x, f, rs = s.grid('glass')
    mid = s.n(rs, 1, 20)
    A = np.broadcast_to(col(.070, .085, .090), x.shape + (3,)) * (1 + .15 * mid)[..., None]
    dust = ss(-.2, 1.4, s.n(rs, .8, 20, .8, aniso=2, angle=np.pi / 2))
    A = mix(A, col(.330, .325, .285), .70 * dust)
    crack = 1 - ss(0, .035, np.abs(s.n(rs, 1.5, 9, 1)))
    A = mix(A, col(.50, .52, .52), .7 * crack)
    s.put(rs, A, .002 * mid - .003 * crack + .002 * dust, .10 + .65 * dust, 0.0)


def rope(s):
    x, f, rs = s.grid('rope')
    tw = np.cos(2 * np.pi * (x / .05 + f / .06))
    g = s.n(rs, 6, 100, .4)
    A = mix(np.broadcast_to(col(.170, .130, .095), x.shape + (3,)), col(.400, .330, .235), .5 + .4 * tw) * (1 + .12 * g)[..., None]
    A = mix(A, col(.330, .300, .245), .6 * ss(.3, 1.5, s.n(rs, 1, 12)))
    s.put(rs, A, .005 * tw + .001 * g, .86 + .04 * g, 0.0, .75 + .25 * tw)


def felt(s):
    x, f, rs = s.grid('felt')
    g, mid = s.n(rs, 12, 110, .3), s.n(rs, .8, 9)
    A = np.broadcast_to(col(.185, .180, .175), x.shape + (3,)) * (1 + .12 * g + .13 * mid)[..., None]
    lap = np.mod(x, 1.0)
    tone = np.array([1.0, .80, 1.22, .92, 1.10, .74, 1.30, .96], F32)[np.floor(x).astype(int) % 8]                       # every strip has its own age
    A = A * tone[..., None]
    grey = ss(.1, 1.1, s.n(rs, .5, 20, .8, aniso=3))                                # chalky, bleached felt between the dark tar
    A = mix(A, col(.365, .355, .335) * (1 + .10 * g)[..., None], .62 * grey)
    seam = (1 - ss(.03, .05, np.abs(lap - .06))) * (.65 + .35 * ss(-.6, .4, s.n(rs, 1, 12)))
    A = mix(A, col(.440, .425, .395), .80 * seam)                                   # light lap with its row of rusty nails
    nail = ((np.mod(lap - .06 + .5, 1) - .5) ** 2 + ((np.mod(f, .10) - .05) ** 2)) < .00011
    A = np.where(nail[..., None], col(.360, .175, .085), A)
    streak = ss(.7, 1.6, s.n(rs, 2, 30, .8, aniso=6, angle=np.pi / 2)) * (1 - ss(.0, .35, np.abs(lap - .10)))
    A = mix(A, col(.345, .190, .105), .55 * streak)
    A = A * (1 - .5 * (1 - ss(.006, .02, lap)))[..., None]
    tar = ss(.9, 1.5, s.n(rs, 1.2, 10, .9))                                         # patches brushed with new tar
    A = mix(A, col(.085, .082, .080), .75 * tar)
    A = mix(A, col(.335, .270, .195), ss(1.35, 1.42, s.n(rs, .6, 40, 1.1)))
    A = mix(A, col(.235, .270, .125), .75 * ss(1.2, 2.0, s.n(rs, .5, 60, .85)))
    s.put(rs, A, .0012 * g + .003 * mid + .005 * (lap < .1), np.where(tar > .5, .35, .88) + .03 * g, 0.0)


def props():
    s = Sheet(AT.PROPS, AT.PROPS_TILE, 1977)
    signs(s), plank(s), log(s), hay(s)
    masonry(s, 'dry', (.10, .15, .08, .13, .17, .09, .14, .11), DARKSTONE, col(.090, .085, .070), .034, .012, seed_moss=.62)
    concrete(s)
    metal_band(s, 'sheet', bare_at=.70, bare=(.56, .57, .57), ribs=.076)
    metal_band(s, 'steel', bare_at=.62, bare=(.55, .54, .52))
    metal_band(s, 'red', (.480, .125, .085), rust_at=.35, bare_at=1.25)
    metal_band(s, 'pale', (.640, .620, .560), rust_at=.35, bare_at=1.25)
    metal_band(s, 'olive', (.245, .300, .240), rust_at=.45, bare_at=1.25)
    ceramic(s, 'porcelain', (.690, .690, .650), (.300, .280, .230)), ceramic(s, 'glaze', (.330, .165, .090), (.250, .230, .190))
    glass(s), rope(s), felt(s)
    s.finish('Props')


# ------------------------------------------------------------------------------------------------------------------ rubble, tile 4 m
def rubble():
    s = Sheet({'all': (0, 4)}, 4.0, 1978)
    rng, rs = s.rng, slice(0, N)
    g, mid = s.n(rs, 8, 120, .5), s.n(rs, .5, 6)
    A = np.broadcast_to(col(.330, .285, .220), (N, N, 3)) * (1 + .12 * mid + .10 * g)[..., None]     # lime, clay and grit between the pieces
    H, R, M = .012 * mid + .002 * g, .90 + .04 * g, np.zeros((N, N), F32)
    pal = {'slate': SLATES * 1.05, 'wood': GREYWOOD * .92, 'char': np.array([(.075, .070, .066)], F32), 'stone': SANDSTONE, 'plaster': np.array([(.610, .585, .525), (.545, .500, .410)], F32),
           'brick': np.array([(.420, .245, .180), (.350, .215, .170)], F32), 'zinc': np.array([(.50, .51, .51)], F32)}
    names = ['slate', 'wood', 'char', 'stone', 'plaster', 'brick', 'zinc']
    share = [.49, .17, .06, .07, .12, .03, .06]
    layers = [(420, 1.15), (1500, .75), (4600, .42)]
    for count, size in layers:
        for kind in rng.choice(len(names), count, p=share):
            k = names[kind]
            lx, ly, t = {'slate': (.13, .10, .010), 'wood': (.42, .035, .030), 'char': (.30, .04, .03), 'stone': (.13, .10, .055), 'plaster': (.12, .10, .025),
                         'brick': (.13, .06, .055), 'zinc': (.20, .07, .012)}[k]
            lx, ly = lx * size * rng.uniform(.6, 1.35) / s.pxm, ly * max(size, .6) * rng.uniform(.7, 1.3) / s.pxm
            a, cx, cy = rng.uniform(0, 6.283), rng.integers(N), rng.integers(N)
            q = int(np.hypot(lx, ly)) + 3
            yy, xx = np.mgrid[-q:q, -q:q].astype(F32)
            u, v = xx * np.cos(a) + yy * np.sin(a), -xx * np.sin(a) + yy * np.cos(a)
            cut = rng.uniform(.6, 1.0)
            e = np.minimum(np.minimum(lx - np.abs(u), ly - np.abs(v)), (lx + ly) * cut - np.abs(u + v * rng.choice((-1, 1))))
            inside = e > 0
            if not inside.any():
                continue
            iy, ix = np.mod(np.arange(cy - q, cy + q), N), np.mod(np.arange(cx - q, cx + q), N)
            w = np.ix_(iy, ix)
            tilt = (u * rng.uniform(-.25, .25) + v * rng.uniform(-.25, .25)) * s.pxm
            top = float(np.median(H[w])) + t * .7 + np.clip(e * s.pxm / .012, 0, 1) * t * .3 + tilt
            on = inside & (top > H[w] - .004)
            c = pal[k][rng.integers(len(pal[k]))] * rng.uniform(.78, 1.22)
            shade = np.where(e < 2.2, 1.28, 1.0) * (1 + (.16 * np.sin(v * .9 + rng.uniform(0, 6)) if k in ('wood', 'char') else 0))
            piece = c[None, None] * (np.ones_like(e) * shade)[..., None] * (1 + .07 * g[w])[..., None]
            A[w] = np.where(on[..., None], piece, A[w])
            H[w] = np.where(on, top, H[w])
            R[w] = np.where(on, {'slate': .50, 'zinc': .38}.get(k, .84), R[w])
            M[w] = np.where(on, .9 if k == 'zinc' else 0, M[w])
    deep = T.blur(H, .05 / s.pxm) - H
    A = A * (1 - np.clip(deep * 22, 0, .62))[..., None]
    dust = ss(-.2, 1.7, s.n(rs, .5, 40, .9))
    A = mix(A, col(.390, .365, .315), .62 * dust)
    M = M * (dust < .45)
    ms = ss(.9, 1.8, s.n(rs, .5, 60, .85))
    A = mix(A, col(.235, .275, .125) * (1 + .2 * g)[..., None], .75 * ms)
    s.put(rs, A, H + .004 * ms, R * (1 - ms) + .92 * ms, M * (1 - ms))
    s.finish('Rubble')



# ------------------------------------------------------------------------------------------------------------------ camp, tile 4 m
def cloth(s, name, paint, seam, seed_warm=(.330, .270, .185), eyelets=True, bleach=(.640, .620, .540), dark=1.0):
    """Heavy cloth: weave, folds, stitched seams with steel eyelets, water marks, mildew, mended places. paint(x, f) = its colour. dark: moonlit tents must stay darker than the lit cliff."""
    x, f, rs = s.grid(name)
    g, mid, big = s.n(rs, 30, 120, .2), s.n(rs, 1.5, 14), s.n(rs, .3, 3)
    fold = np.abs(s.n(rs, .8, 9, 1.1, aniso=3, angle=np.pi / 2))
    weave = np.sin(2 * np.pi * x / .016) * np.sin(2 * np.pi * f / .016)
    A = paint(x, f) * (1 + .07 * g + .06 * mid + .13 * big + .04 * weave)[..., None]
    A = mix(A, col(*bleach) * (1 + .06 * g)[..., None], .50 * ss(.1, 1.5, s.n(rs, .4, 9, .9)))       # bleached by many summers
    A = A * (1 - .20 * (1 - ss(0, .22, fold)))[..., None]                                             # dirt sits in the folds
    ring = np.abs(s.n(rs, .5, 5, 1.0) - .75)
    A = mix(A, col(*seed_warm), .55 * (1 - ss(.02, .16, ring)))                                       # edges of dried water marks
    A = mix(A, col(.170, .175, .110), .55 * ss(1.15, 2.0, s.n(rs, .6, 30, .9)))                      # mildew
    H = .0065 * np.clip(fold, 0, 1) + .0022 * mid + .0005 * weave
    R, M = .90 + .03 * g, np.zeros(x.shape, F32)
    q = np.mod(x + .004 * mid, seam)
    lap = ss(0, .004, q) * (1 - ss(.034, .038, q))
    stitch = lap * ((np.abs(q - .008) < .0022) | (np.abs(q - .030) < .0022)) * (np.mod(f, .016) < .010)
    A = A * (1 - .16 * lap)[..., None]
    A = mix(A, col(.560, .520, .420), .85 * stitch)
    H = H + .0030 * lap - .0014 * stitch
    if eyelets:
        r = np.hypot(q - .072, np.mod(f, .14) - .07)
        rim = ss(.0085, .0100, r) * (1 - ss(.0175, .0190, r))
        A = mix(mix(A, col(.560, .550, .510), rim), col(.030, .028, .025), 1 - ss(.0085, .0100, r))
        H, R, M = H + .0030 * rim, R * (1 - rim) + .38 * rim, rim
    pxm = s.pxm
    for _ in range(5 if AT.span(name) > .4 else 2):                                                   # sewn-on patches of other cloth
        a, b, c, d = s.rng.uniform(0, s.tile), s.rng.uniform(.05, AT.span(name) - .05), s.rng.uniform(.06, .16), s.rng.uniform(.05, .10)
        u = np.abs(np.mod(x - a + s.tile / 2, s.tile) - s.tile / 2)
        e = np.minimum(c - u, d - np.abs(f - b))
        on = ss(0, 2 * pxm, e)
        A = mix(A, col(*[(.470, .440, .330), (.300, .310, .290), (.520, .400, .270)][s.rng.integers(3)]) * (1 + .07 * g + .05 * weave)[..., None], on)
        A = mix(A, col(.120, .105, .085), .8 * on * (np.abs(e - .010) < .0025) * (np.mod(x + f, .018) < .011))
        H, M = H + .0024 * on, M * (1 - on)
    s.put(rs, A * dark, H, R, M, .80 + .20 * ss(0, .25, fold))


def splinter(x, f):
    """Printed splinter pattern of old army shelter cloth: straight-edged green and brown pieces over tan, fine rain strokes."""
    rng = np.random.default_rng(45)
    A = np.broadcast_to(col(.560, .500, .350), x.shape + (3,)).copy()
    for c, n in (((.250, .330, .215), 34), ((.350, .215, .130), 26)):
        for _ in range(n):
            cx, cy, k, m = rng.uniform(0, 4), rng.uniform(-.05, .75), rng.integers(3, 6), rng.uniform(.12, .30)
            u = np.mod(x - cx + 2, 4) - 2
            on = np.ones(x.shape, bool)
            for a in np.sort(rng.uniform(0, 2 * np.pi, k + 1)):
                on &= u * np.cos(a) + (f - cy) * np.sin(a) * 1.6 < m * rng.uniform(.35, .9)
            on &= (np.abs(u) < .42) & (np.abs(f - cy) < .30)
            A[on] = c
    for _ in range(420):
        cx, cy, ln = rng.uniform(0, 4), rng.uniform(0, .68), rng.uniform(.03, .10)
        u = np.mod(x - cx + 2, 4) - 2
        A[(np.abs(u + .12 * (f - cy)) < .0022) & (np.abs(f - cy) < ln / 2)] = (.200, .245, .160)
    return A


def sod(s):
    x, f, rs = s.grid('sod')
    a, b, c = s.n(rs, 8, 120, .2, aniso=6, angle=1.2), s.n(rs, 8, 120, .2, aniso=6, angle=1.9), s.n(rs, 6, 80, .4)
    h = np.maximum(a, b)
    A = mix(np.broadcast_to(col(.170, .125, .080), x.shape + (3,)), col(.360, .365, .175), ss(-.3, 1.6, h))
    A = mix(A, col(.560, .480, .270), .75 * ss(.2, 1.6, s.n(rs, .8, 30, .9)) * ss(-.2, 1.4, h))         # dead grass
    A = mix(A, col(.225, .155, .100) * (1 + .20 * c)[..., None], ss(.55, .95, s.n(rs, 1, 20, .9)))      # bare earth and roots
    A = mix(A, col(.480, .455, .400), ss(1.75, 1.85, s.n(rs, 4, 40, .8)))
    s.put(rs, A, .008 * h + .006 * c, .94 + .02 * c, 0.0, .5 + .5 * ss(-.5, 1.0, h))


def camp():
    s = Sheet(AT.CAMP, AT.CAMP_TILE, 1979)
    flat = lambda *c: lambda x, f: np.broadcast_to(col(*c), x.shape + (3,))  # noqa: E731
    cloth(s, 'canvas', flat(.560, .520, .395), 4 / 6, dark=.70)
    cloth(s, 'fieldgrey', flat(.375, .370, .270), 4 / 5, (.250, .225, .165), bleach=(.560, .540, .440), dark=.84)
    cloth(s, 'splinter', splinter, 1.0, dark=.83)
    sod(s)
    cloth(s, 'sack', flat(.540, .430, .285), .5, eyelets=False, dark=.85)
    strips = lambda x, f: np.array([(.300, .340, .180), (.420, .300, .170), (.230, .270, .170), (.520, .450, .270), (.180, .200, .130)], F32)[(np.floor(x / .5).astype(int)) % 5]  # noqa: E731
    cloth(s, 'net', strips, 4.0, eyelets=False)

    def check(x, f):
        a, b = (np.mod(x, .10) < .05).astype(F32), (np.mod(f, .10) < .05).astype(F32)
        return mix(np.broadcast_to(col(.700, .660, .580), x.shape + (3,)), col(.500, .120, .100), .5 * a + .5 * b)
    cloth(s, 'blanket', check, 2.0, eyelets=False)
    metal_band(s, 'can', (.330, .360, .240), rust_at=.40, bare_at=.92)
    s.finish('Camp')

# ------------------------------------------------------------------------------------------------------------------ wood, tile 2 m
def painted_wood(s, name, tones, under, worn_at):
    """Crate boards with old brushed paint: grain and gaps show through, the paint is gone at the edges of the boards and along the grain. No metal anywhere: fittings are steel in the Props set."""
    x, f, rs = s.grid(name)
    step = AT.span(name) / AT.COURSES[name]
    A, H, gap, g, q = plank_field(s, rs, f, x, step, GREYWOOD, 5, joint=1.0, gap_w=.004)
    v = np.mod(f, step)
    edge = 1 - ss(.004, .030, np.minimum(v, step - v))                                # boards wear at their edges first
    fine, mid = s.n(rs, 4, 150, .5, aniso=7), s.n(rs, 1, 14, .9)
    wear = .55 * mid + .60 * fine + .75 * edge
    keep = 1 - ss(worn_at, worn_at + .16, wear)
    thin = (1 - ss(worn_at - .75, worn_at, wear)) * .45 + .55                           # brushed out thin before it is gone
    P = np.array(tones, F32)[s.rng.choice(len(tones), 512)][q] * (1 + .07 * s.n(rs, .7, 9) + .10 * g)[..., None]
    lip = keep * (1 - keep) * 4                                                          # raised, dirty rim of the paint
    A = mix(mix(A * .92, col(*under), .35 * (1 - keep)), P, keep * thin)
    A = A * (1 - .22 * lip)[..., None]
    run = ss(.5, 1.8, s.n(rs, 1.5, 40, .8, aniso=5, angle=np.pi / 2))
    A = mix(A, col(.185, .165, .135), .50 * run)                                      # dirty water ran down over the boards
    A = mix(A, col(.215, .235, .130), .55 * ss(1.1, 2.0, s.n(rs, 1, 60, .85)))
    H = .55 * H + .0011 * keep + .0009 * lip + .0009 * fine * (1.2 - .7 * keep) + .0006 * g
    s.put(rs, mix(A, A * .28, gap), H, .88 + .04 * g - keep * (.27 - .06 * mid) + .06 * run, 0.0, 1 - .5 * gap)


def bare_wood(s, name, palette, silver, amount, joint):
    """Unpainted: dark oak whose tar is worn to silver, or grey weathered softwood; drying cracks along the grain."""
    x, f, rs = s.grid(name)
    A, H, gap, g, q = plank_field(s, rs, f, x, AT.span(name) / AT.COURSES[name], palette, 6, joint=joint, gap_w=.004)
    fine = s.n(rs, 4, 170, .5, aniso=9)
    A = mix(A, col(*silver) * (1 + .18 * g + .10 * fine)[..., None], amount * ss(.0, 1.1, s.n(rs, 1.0, 24, .8, aniso=6)))
    check = 1 - ss(0, .10, np.abs(s.n(rs, 1.5, 22, .9, aniso=14)))
    check = check * ss(-.2, .8, s.n(rs, 1, 6))
    A = A * (1 - .55 * check)[..., None]
    knot = ss(1.8, 2.2, s.n(rs, 5, 16, .5, aniso=2))
    A = A * (1 - .45 * knot)[..., None]
    A = mix(A, col(.215, .235, .130), .55 * ss(1.1, 2.0, s.n(rs, 1, 60, .85)))
    H = .6 * H - .0035 * check + .0010 * fine
    s.put(rs, mix(A, A * .3, gap), H, .84 + .05 * g - .10 * ss(.2, 1.4, fine) + .06 * check, 0.0, 1 - .4 * check)


def wood():
    s = Sheet(AT.WOOD, AT.WOOD_TILE, 1981)
    painted_wood(s, 'woodpale', ((.500, .485, .425), (.450, .440, .390), (.530, .500, .420), (.470, .470, .430)), (.330, .285, .225), .55)
    painted_wood(s, 'woodolive', ((.235, .270, .185), (.205, .245, .175), (.265, .285, .190), (.225, .245, .190)), (.330, .285, .225), .75)
    bare_wood(s, 'oak', np.array([(.180, .155, .132), (.210, .184, .156), (.155, .134, .120)], F32), (.400, .360, .300), .75, 1.7)
    bare_wood(s, 'bare', GREYWOOD, (.470, .455, .420), .45, 1.3)
    s.finish('Wood')


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    want = sys.argv[1:] or ['house', 'props', 'rubble', 'camp', 'wood']
    for key in want:
        {'house': house, 'props': props, 'rubble': rubble, 'camp': camp, 'wood': wood}[key]()
    json.dump([dict(name='VEL_' + n, base=str(OUT / ('T_VEL_%s_BC.png' % n)), normal=str(OUT / ('T_VEL_%s_N.png' % n)), orm=str(OUT / ('T_VEL_%s_ORM.png' % n)), has_metal=n != 'Wood')
               for n in ('House', 'Props', 'Rubble', 'Camp', 'Wood')], open(OUT / 'sets.json', 'w'), indent=1)
