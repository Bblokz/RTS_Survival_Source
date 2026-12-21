"""Ger_FrankfurtOder round 1+: heights and paint for the whole (extended) landscape. Desktop Python.

    python Source/Tools/TramMap/fo_terrain.py <tag>      # writes Saved/TramMap/<tag>/terrain.r16, <Layer>.r8, layout.json

Layers (MI_RTS_Landscape_Berlin): BerlinRubble (pale rubble ground), BerlinAsh (darker ash), BerlinCobble (pale
gravel; reads as a bald disc when laid solid, so only as speckle), BerlinScrub (weeds / grass), BerlinMud (dark earth).
Masks are feathered and noise-warped: a hard polygon or a solid disc reads as a decal (issues 2 and 4).
"""
import json
import math
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter, distance_transform_edt

import fo_world as W
import fo_districts as DI

TAG = sys.argv[1] if len(sys.argv) > 1 else 'r1'
OUT = W.SAVED / TAG
OUT.mkdir(parents=True, exist_ok=True)
LAND = W.LAND
NX, NY = LAND['verts_x'], LAND['verts_y']
X0, Y0 = LAND['corner']
# arrays are [j, i] = [y index, x index]; files are written row by row along X (index j * NX + i)
Y, X = np.mgrid[Y0:Y0 + NY * 100:100, X0:X0 + NX * 100:100].astype(float)
RNG = np.random.default_rng(1945)
RIM_BAND = (8000.0, 1500.0)    # ease from 80 m to 15 m inside the landscape edge (all of it outside the play area)


def noise(sigma_cm, seed, amp=1.0):
    r = np.random.default_rng(seed).standard_normal(X.shape)
    g = gaussian_filter(r, sigma_cm / 100.0, mode='wrap')
    return amp * g / (g.std() + 1e-9)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def poly_mask(polys, feather_cm, warp=0.0, seed=0):
    """soft 0..1 mask of polygons (world cm), feathered by feather_cm, edge warped by +-warp cm of noise"""
    img = Image.new('L', (NX, NY), 0)
    d = ImageDraw.Draw(img)
    for poly in polys:
        d.polygon([((x - X0) / 100.0, (y - Y0) / 100.0) for x, y in poly], 255)
    m = np.asarray(img, float) / 255.0
    inside = distance_transform_edt(m) * 100.0
    outside = distance_transform_edt(1 - m) * 100.0
    sd = np.where(m > 0.5, -inside, outside)                 # signed distance, negative inside
    if warp:
        sd = sd + noise(900, seed, warp) + noise(250, seed + 1, warp * 0.35)
    return smooth(feather_cm / 2.0, -feather_cm / 2.0, sd)


def line_dist(points):
    return W.dist_to_line(X, Y, points)


# ------------------------------------------------------------------------------------------------ heights
def heights():
    h = np.zeros(X.shape)
    # town: a very low swell (+-25 cm) so the flats are not dead level
    h += noise(9000, 11, 14.0) + noise(2500, 12, 6.0)
    # station hill
    mid = W.scarp_mid(X)
    hill = W.scarp_profile(Y - mid)
    # the plateau rises a little to the west beyond the play area (backdrop), and has its own soft swell
    hill += smooth(-41000, -70000, Y) * 450.0 + (hill > 1700) * (noise(6000, 13, 18.0))
    h = np.where(hill >= 5, hill, h)
    # flat yards
    for r, z, feather in ((W.REG['start_yard'], None, 2500), (W.REG['depot_yard'], 0.0, 1600),
                          (W.REG['forge_meadow'], 0.0, 2000)):
        if 'blob' in r:
            c, rad = r['blob']['at'], r['blob']['r']
            m = smooth(rad + feather, rad, np.hypot(X - c[0], Y - c[1]))
        else:
            m = poly_mask([W.rect_pts(r['rect'])], feather)
        target = np.full(X.shape, W.PLATEAU_Z) if z is None else np.full(X.shape, z)
        if z is None:
            m = m * (hill > 1600)
        h = h * (1 - m) + target * m
    # craters (layout blobs): bowl + low rim
    for r in W.L0['regions']:
        if r['look'] == 'crater':
            c, rad = r['blob']['at'], r['blob']['r']
            q = np.hypot(X - c[0], Y - c[1]) / rad
            h += -115.0 * np.clip(1 - q * q, 0, 1) ** 1.5 + 32.0 * np.exp(-((q - 1.15) / 0.22) ** 2)
    # round 10 (owner: districts with their own look): shell craters of the Schussfeld, Brueckenkopf, churchyard
    for cx, cy, rad, _ in DI.CRATERS:
        q = np.hypot(X - cx, Y - cy) / rad
        h += -95.0 * np.clip(1 - q * q, 0, 1) ** 1.5 + 26.0 * np.exp(-((q - 1.15) / 0.22) ** 2)
    # ramps: road surface linear in arc length; walls (steep 1.5 m band) on both sides wherever it cuts or fills
    ramp_info = {}
    for rid, rp in W.RAMPS.items():
        pts = W.STREETS[rp['street']][0]
        d, s = line_dist(pts)
        t = np.clip((s - rp['s0']) / (rp['s1'] - rp['s0']), 0.0, 1.0)
        zr = rp['z0'] + (rp['z1'] - rp['z0']) * t
        half = rp['width'] / 2.0 + 150.0                       # road + kerb strip
        on = (s > rp['s0'] - 2500) & (s < rp['s1'] + 2500)
        w = smooth(half + 150.0, half, d) * on
        h = h * (1 - w) + zr * w
        ramp_info[rid] = dict(half=half)
    # river: bed, banks, groynes; the dam under the bridge deck stays at road level
    yc = W.river_centre(X)
    hw = W.river_half(X)
    dr = np.abs(Y - yc)
    bank = smooth(hw - 900.0, hw + 250.0, dr)                  # 0 in the channel, 1 on land
    qw = W.quay_weight(X)                                      # quay stretch: a vertical stone face at dr = hw
    bank = bank * (1 - qw) + smooth(hw - 40.0, hw + 40.0, dr) * qw
    bed = W.BED_Z + 160.0 * noise(3000, 21) * 0.4
    h = h * bank + bed * (1 - bank)
    # groynes (Buhnen) off the west bank: stone dams at -110 (75 cm over the water), every ~62 m
    groynes = []
    for gx in np.arange(-48000.0, 48001.0, 6200.0):
        if abs(gx - W.BRIDGE_AT[0]) < 5200 or W.quay_weight(gx) > 0 or W.quay_weight(gx + 2500) > 0:
            continue
        y0 = float(W.river_centre(gx) - W.river_half(gx))
        length = 1500.0 + 500.0 * math.sin(gx / 3100.0)
        groynes.append(dict(x=float(gx), y0=y0 - 300.0, y1=y0 + length, skew=-6.0))
        a = math.radians(-6.0)
        ux, uy = math.sin(a), math.cos(a)                      # mostly +y (into the river), skewed downstream
        px, py = X - gx, Y - (y0 - 300.0)
        along = px * ux + py * uy
        across = np.abs(-px * uy + py * ux)
        m = smooth(260.0, 120.0, across) * smooth(-10.0, 80.0, along) * smooth(length + 300.0, length, along)
        h = np.maximum(h, h * (1 - m) + (-110.0 - along * 0.012) * m)
    # bridge dam: road level 0 -> tiny camber; steep sides under the deck overhang
    bx, by = W.BRIDGE_AT
    ca, sa = math.cos(W.BRIDGE_ANGLE), math.sin(W.BRIDGE_ANGLE)
    along = (X - bx) * ca + (Y - by) * sa
    across = np.abs(-(X - bx) * sa + (Y - by) * ca)
    dam = smooth(W.BRIDGE_DAM_HALF + 80.0, W.BRIDGE_DAM_HALF, across) * smooth(W.BRIDGE_LEN / 2 + 600, W.BRIDGE_LEN / 2, np.abs(along))
    h = h * (1 - dam) + 25.0 * dam
    # beyond the river: Dammvorstadt flats rising gently to the east rim (backdrop)
    east = smooth(37500.0, 42000.0, Y - (yc - 33800.0))
    h += east * (smooth(45000, 80000, Y) * 600.0 + noise(7000, 31, 35.0) * smooth(42000, 52000, Y))
    # landscape rim (issue 7): the outer band eases to an edge profile that the horizon skirt planes continue exactly.
    # N / S edges: the smoothed cross-section of the town and hill near the edge (river filled to bank level), fitted
    # as a polyline with knots every 25 m (one pitched plane per knot span); W / E edges: one height each.
    X1, Y1 = X0 + (NX - 1) * 100, Y0 + (NY - 1) * 100
    band = lambda d: smooth(RIM_BAND[0], RIM_BAND[1], d)
    ys = Y[:, 0]
    knots_y = np.linspace(Y0, Y1, int(round((Y1 - Y0) / 2500.0)) + 1)
    edges = {}
    for name, sl in (('N', slice(NX - 120, NX - 80)), ('S', slice(80, 120))):
        prof = np.maximum(h[:, sl].mean(axis=1), 0.0)
        prof = gaussian_filter(prof, 30.0, mode='nearest')
        edges[name] = np.interp(knots_y, ys, prof)
    cW = float(np.median(h[:150, :]))
    cE = float(np.median(np.maximum(h[-150:, :], 0.0)))
    for name in ('N', 'S'):
        k = edges[name]
        k[0], k[-1] = cW, cE
        edges[name] = k
    wN, wS = band(X1 - X), band(X - X0)
    wW, wE = band(Y - Y0), band(Y1 - Y)
    tN = np.interp(Y, knots_y, edges['N'])
    tS = np.interp(Y, knots_y, edges['S'])
    wsum = wN + wS + wW + wE
    target = (wN * tN + wS * tS + wW * cW + wE * cE) / np.maximum(wsum, 1e-6)
    rim = np.clip(np.maximum.reduce([wN, wS, wW, wE]), 0, 1)
    h = h * (1 - rim) + target * rim
    skirt = dict(knots_y=knots_y.tolist(), N=edges['N'].tolist(), S=edges['S'].tolist(), W=cW, E=cE,
                 rect=[X0, Y0, X1, Y1])
    return h, dict(groynes=groynes, ramps=ramp_info, rim=rim, river_d=dr - hw, hill=hill, skirt=skirt)


# ------------------------------------------------------------------------------------------------ paint
LAYERS = ['BerlinRubble', 'BerlinAsh', 'BerlinCobble', 'BerlinScrub', 'BerlinMud']


def paint(h, info):
    n_big, n_mid, n_fine = noise(5200, 41), noise(1400, 42), noise(380, 43)
    R = np.ones(X.shape)
    A = np.clip(0.42 + 0.28 * n_big + 0.18 * n_mid + 0.08 * n_fine, 0.0, 0.95)
    C = np.clip(0.10 * n_fine + 0.06 * n_mid - 0.04, 0.0, 0.25)
    S = np.clip(0.14 * n_big + 0.16 * n_mid - 0.16, 0.0, 0.45)       # town: ash-grey rubble ground (as Ger_Berlin), weeds in patches
    M = np.clip(0.12 * n_mid - 0.05 + 0.1 * n_fine, 0.0, 0.4)
    streets = {}
    near_any = np.full(X.shape, np.inf)
    for sid, (pts, width, kind) in W.STREETS.items():
        d, _ = line_dist(pts)
        streets[sid] = d
        near_any = np.minimum(near_any, d - width / 2.0)
    # vacant lots and yards away from the streets: weeds (scrub) with mud in the hollows
    lots = smooth(600.0, 2400.0, near_any) * (info['hill'] < 50)
    S = np.maximum(S, lots * np.clip(0.05 + 0.3 * n_mid + 0.2 * n_big, 0, 0.55))
    # along the street edges: ash and grime, a little gravel at the kerbs (the lane splines carry the surface)
    edge = smooth(500.0, 0.0, near_any)
    A = np.maximum(A, edge * 0.7)
    C = np.maximum(C, smooth(260.0, 40.0, np.abs(near_any - 150.0)) * 0.22 * (n_fine > 0))
    # hill: scrub and mud streaks on the face, the bench as a dark path, the top edge lighter (worn)
    face = smooth(30.0, 120.0, np.minimum(info['hill'], 1800.0 - info['hill'])) * (info['hill'] > 30)
    gy = np.gradient(h, axis=0) / 100.0
    gx = np.gradient(h, axis=1) / 100.0
    slope = np.hypot(gx, gy)
    S = np.maximum(S, face * np.clip(0.55 + 0.25 * n_mid, 0, 0.9))
    M = np.maximum(M, face * smooth(0.35, 0.8, slope) * np.clip(0.45 + 0.35 * noise(500, 44), 0, 0.85))
    bench = smooth(140.0, 30.0, np.abs(info['hill'] - W.BENCH_Z)) * (slope < 0.25)
    M = np.maximum(M, bench * 0.55)
    # plateau: dry grass patches, ash round the base
    plateau = info['hill'] > 1790
    S = np.where(plateau, np.maximum(S, np.clip(0.1 + 0.3 * n_big + 0.2 * n_mid, 0, 0.6)), S)
    # river: mud banks and groyne fields, scrub on the dike crown
    rd = info['river_d']
    M = np.maximum(M, smooth(900.0, -200.0, rd) * 0.95)
    S = np.maximum(S, smooth(300.0, 900.0, rd) * smooth(2600.0, 1200.0, rd) * 0.6)
    # meadows (Oder meadows polygon) and the Forge field: grass, trodden mud, no hard square
    meadow = poly_mask([W.REG['meadows']['polygon']], 2600.0, 900.0, 51)
    S = np.maximum(S, meadow * np.clip(0.75 + 0.15 * n_mid, 0, 1))
    field = poly_mask([W.rect_pts(W.REG['forge_meadow']['rect'])], 1800.0, 700.0, 52)
    M = np.maximum(M, field * np.clip(0.25 + 0.3 * n_mid, 0, 0.6))
    A = A * (1 - 0.6 * np.maximum(meadow, field))
    # round 2 (owner: "the field looks dropped in"): a perimeter track round the fence, gravel and trodden mud, 4-12 m
    # outside the field edge, crisp enough to frame the field from the camera
    fr = W.REG['forge_meadow']['rect']
    fdx = np.abs(X - fr['at'][0]) - fr['size'][0] / 2.0
    fdy = np.abs(Y - fr['at'][1]) - fr['size'][1] / 2.0
    fsd = np.where((fdx > 0) | (fdy > 0), np.hypot(np.maximum(fdx, 0), np.maximum(fdy, 0)), np.maximum(fdx, fdy))
    fsd = fsd + noise(500, 56, 80.0)
    apron = smooth(250.0, 450.0, fsd) * smooth(1250.0, 1050.0, fsd)
    C = np.maximum(C, apron * np.clip(0.55 + 0.25 * n_fine, 0, 0.85))
    M = np.maximum(M, apron * np.clip(0.25 + 0.3 * n_mid, 0, 0.5))
    S = S * (1 - 0.9 * apron)
    # HQ yard: trampled ash and gravel, a warped edge (issue 4: no pale disc)
    yard = W.REG['start_yard']['blob']
    yard_m = smooth(yard['r'] + 1500.0, yard['r'] - 1500.0, np.hypot(X - yard['at'][0], Y - yard['at'][1])
                    + noise(1200, 53, 600.0))
    A = np.maximum(A, yard_m * np.clip(0.55 + 0.25 * n_mid, 0, 0.9))
    M = np.maximum(M, yard_m * np.clip(0.2 + 0.25 * n_fine, 0, 0.45))
    S = S * (1 - 0.7 * yard_m)
    # Markt: worn paving -> rubble + gravel speckle, warped edge (no disc)
    mk = W.REG['markt']['blob']
    mk_m = smooth(mk['r'] + 1200.0, mk['r'] - 1000.0, np.hypot(X - mk['at'][0], Y - mk['at'][1]) + noise(900, 54, 500.0))
    C = np.maximum(C, mk_m * np.clip(0.6 + 0.25 * n_fine, 0, 0.85))      # r4: the Markt reads paved (setts)
    S = S * (1 - 0.8 * mk_m)
    # depot yard: ash, oil-dark mud, gravel ballast speckle
    dep = poly_mask([W.rect_pts(W.REG['depot_yard']['rect'])], 1400.0, 500.0, 55)
    A = np.maximum(A, dep * 0.75)
    M = np.maximum(M, dep * np.clip(0.15 + 0.2 * n_fine, 0, 0.32))       # r4: oil stains, not blotches
    C = np.maximum(C, dep * np.clip(0.15 + 0.2 * n_fine, 0, 0.35))
    S = S * (1 - 0.8 * dep)
    # craters: dark mud and ash
    for r in W.L0['regions']:
        if r['look'] in ('crater', 'radix'):
            c, rad = r['blob']['at'], r['blob']['r']
            q = np.hypot(X - c[0], Y - c[1]) + noise(400, 56, 120.0)
            M = np.maximum(M, smooth(rad * 1.1, rad * 0.5, q) * 0.55)
            A = np.maximum(A, smooth(rad * 1.6, rad, q) * 0.25)       # r2: no pale halo rings
    # round 10: district accents (owner plan A) and the infantry trails
    dm = {k: poly_mask([list(g.exterior.coords) for g in getattr(v, 'geoms', [v])], 1600.0, 400.0, 60 + i)
          for i, (k, v) in enumerate(DI.POLYS.items())}
    A = np.maximum(A, dm['schussfeld'] * np.clip(0.6 + 0.3 * n_mid, 0, 0.95))          # burnt, razed
    M = np.maximum(M, dm['schussfeld'] * np.clip(0.25 + 0.35 * n_fine, 0, 0.6))
    S = S * (1 - 0.8 * dm['schussfeld'])
    C = np.maximum(C, dm['speicher'] * np.clip(0.45 + 0.3 * n_fine, 0, 0.75))           # yard hardstanding
    A = np.maximum(A, dm['speicher'] * 0.35)
    S = S * (1 - 0.7 * dm['speicher'])
    S = np.maximum(S, dm['kirchviertel'] * np.clip(0.45 + 0.35 * n_mid, 0, 0.85))       # churchyard grass
    A = A * (1 - 0.5 * dm['kirchviertel'])
    M = np.maximum(M, dm['brueckenkopf'] * np.clip(0.3 + 0.35 * n_mid, 0, 0.7))         # churned earth
    S = S * (1 - 0.6 * dm['brueckenkopf'])
    C = np.maximum(C, dm['depot'] * np.clip(0.3 + 0.25 * n_fine, 0, 0.6))
    for cx, cy, rad, _ in DI.CRATERS:
        q = np.hypot(X - cx, Y - cy) + noise(400, 57, 100.0)
        M = np.maximum(M, smooth(rad * 1.1, rad * 0.5, q) * 0.6)
        A = np.maximum(A, smooth(rad * 1.6, rad, q) * 0.3)
    for tid, t in DI.TRAILS.items():
        d, _ = line_dist(t['pts'])
        tr = smooth(DI.TRAIL_W * 0.75, DI.TRAIL_W * 0.3, d + noise(300, 58, 40.0))
        M = np.maximum(M, tr * 0.7)
        S = S * (1 - tr)
    # east bank beyond the river: fields and scrub
    east = smooth(37000.0, 41000.0, Y - (W.river_centre(X) - 33800.0)) * (info['river_d'] > 0)
    S = np.maximum(S, east * np.clip(0.55 + 0.3 * n_big, 0, 0.9))
    # round 2 (owner: "one plain grey-beige", renders read near-white): ash only as an accent, broad soft mud and
    # rubble variation everywhere so the ground has depth without blotches
    A = A * 0.6
    M = np.maximum(M, np.clip(0.15 * n_big + 0.1 * n_mid, 0.0, 0.22))
    # the rim band goes to the skirt's look: rubble with a little ash
    rim = info['rim']
    S, M, C = S * (1 - rim), M * (1 - rim), C * (1 - rim)
    A = A * (1 - rim) + 0.18 * rim
    # normalise: weights in priority order (later layers sit on earlier ones)
    def compose(wts):
        o = np.zeros_like(wts)
        rest = np.ones(X.shape)
        for k in (4, 3, 2, 1):
            take = np.minimum(wts[k], 1.0) * rest
            o[k] = take
            rest = rest - take
        o[0] = rest
        return o
    w = np.stack([R, A, C, S, M]).clip(0, None)
    # round 9 (owner item 2, measured): calibrate the play-area layer shares to Ger_Berlin's (Saved/Berlin/gaps after_*:
    # rubble .67 (+ glass .02), ash .14, cobble .057, mud .07, scrub .038); each accent layer is scaled uniformly, so the
    # hill-face mud, the landing-field meadow and the paved Markt keep their relative look
    play = (X >= W.PLAY['xmin']) & (X <= W.PLAY['xmax']) & (Y >= W.PLAY['ymin']) & (Y <= W.PLAY['ymax'])
    target = {1: 0.14, 2: 0.057, 3: 0.045, 4: 0.08}
    for _ in range(8):
        out = compose(w)
        for k, t in target.items():
            cur = float(out[k][play].mean())
            if cur > 1e-4:
                w[k] = w[k] * np.clip(t / cur, 0.5, 2.0)
    out = compose(w)
    info['calibrated'] = {k: round(float(out[k][play].mean()), 3) for k in range(5)}
    out = gaussian_filter(out, (0, 0.8, 0.8))
    out /= out.sum(axis=0, keepdims=True)
    q = np.diff(np.rint(out.cumsum(axis=0) * 255), axis=0, prepend=0).astype('uint8')
    assert (q.astype(int).sum(axis=0) == 255).all()
    return q


def main():
    h, info = heights()
    h = np.where(info['rim'] > 0.999, h, gaussian_filter(h, 0.55))
    weights = paint(h, info)
    files = dict(height=str(OUT / 'terrain.r16'), layers={})
    np.rint(32768 + h * 1.28).clip(0, 65535).astype('<u2').tofile(files['height'])
    for name, wgt in zip(LAYERS, weights):
        p = OUT / (name + '.r8')
        wgt.tofile(p)
        files['layers'][name] = str(p)
    lay = dict(W.L0)
    lay['landscape'] = dict(components_x=LAND['comps_x'], components_y=LAND['comps_y'], quads_per_component=QUADS,
                            quad_cm=100, corner=LAND['corner'], size_x=LAND['comps_x'] * W.COMP,
                            size_y=LAND['comps_y'] * W.COMP, verts_x=NX, verts_y=NY)
    lay['layers'] = LAYERS
    lay['files'] = files
    lay['r1'] = dict(groynes=info['groynes'], skirt=info['skirt'])
    (OUT / 'layout.json').write_text(json.dumps(lay))
    # previews: shaded height + layer colours
    shade = np.clip(0.5 + (np.gradient(h, axis=1) - np.gradient(h, axis=0)) * 0.02, 0, 1)
    cols = np.array([[176, 168, 158], [110, 104, 98], [205, 200, 190], [120, 128, 84], [84, 70, 58]], float)
    rgb = np.tensordot(weights.astype(float) / 255.0, cols, axes=(0, 0))
    rgb = rgb * (0.55 + 0.6 * shade[..., None])
    water = (h < W.WATER_Z)
    rgb[water] = rgb[water] * 0.35 + np.array([30, 52, 60]) * 0.65
    img = np.clip(rgb, 0, 255).astype('uint8').transpose(1, 0, 2)[::-1]      # rows = x (north up), cols = y (east right)
    Image.fromarray(img).save(OUT / 'preview_paint.png')
    print(OUT, 'h', round(float(h.min())), round(float(h.max())), 'groynes', len(info['groynes']), 'calibrated', info.get('calibrated'))


QUADS = W.QUADS
if __name__ == '__main__':
    main()
