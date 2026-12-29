"""Spree Maltworks A2 for hall and vaults. Run with 2048 for a study or 4096 for delivery."""
import os
import sys
import time
from types import SimpleNamespace
from pathlib import Path

os.environ.update(OMP_NUM_THREADS="4", OPENBLAS_NUM_THREADS="1", MKL_NUM_THREADS="1")
HERE = Path(__file__).resolve().parent
for sibling in ("gate", "column"):
    sys.path.insert(0, str(HERE.parent / sibling))

import paint_hall as original
from paint_hall import Geo, cv2, np, smooth, mix, luma, rgb, hblend, grain, rnd, dist, sample
from paint_column_a2 import fissure
from paint_gate_a2 import cavity, impacts
from scipy.spatial import cKDTree

cv2.setNumThreads(3)
sat = lambda value: np.clip(value, 0, 1)


def pulse(distance, radius):
    return smooth(radius, 0, np.abs(distance))


def basis(x, y, z, nx, ny, nz):
    top = abs(nz) > .71
    across = abs(nx) > abs(ny)
    return np.where(across & ~top, y, x), np.where(top, y, z), across, top


def courses(u, v, w, h, fields, phase=.5, wrapped=0, kind="brick", custom=None):
    """The column's bedding and arris treatment, scaled to brewery units."""
    mid, wear, chip, streak, edge = fields
    brick = kind == "brick"
    tile = kind == "tile"
    uu = u + .013 * chip if brick else u
    vv = v + .009 * chip if brick else v
    row = np.floor(vv / h)
    across = uu / w + phase * (row % 2)
    unit = np.floor(across)
    a, b = across - unit - .5, vv / h - row - .5
    if wrapped:
        unit %= wrapped
    du, dv = (.5 - abs(a)) * w, (.5 - abs(b)) * h
    if custom is not None:
        use, radial, bed = custom
        du, dv = np.where(use, radial, du), np.where(use, bed, dv)
    seam = np.minimum(du, dv)
    corner = smooth(.15, .018, np.maximum(du, dv))
    fade = smooth(.12, .48, .54 * wear + .47 * chip + .31 * mid + .36 * edge + .22 * corner)
    wash = smooth(-.29, .42, .62 * streak + .48 * wear + .55 * chip)
    # Depth, pitching, and colour are keyed per unit. Flush pointing breaks up the joints.
    key = rnd(unit, row, 51)
    proud = (key - .5) * (.033 if brick else .057)
    tilt = (rnd(unit, row, 14) - .5) * a * .038 + (rnd(unit, row, 16) - .5) * b * .034
    d = seam + chip * .019 - fade * (.026 + .028 * corner)
    width = .055 if brick else (.062 if tile else .077)
    bed = smooth(width, .005, d + .017 * (1 - wash))
    arris = smooth(width * 1.52, .009, d)
    chipout = fade * smooth(.116 if brick else .18, .012, seam) * (.53 + .47 * wash)
    worn = smooth(width, min(.12, h * .49), seam) * smooth(.32, .94, key + .48 * wear)
    face = proud + tilt - worn * (.012 if brick else .022)
    pointing = -.007 - wash * (.031 if brick else .042) + .011 * chip
    height = mix(face - .009 * arris, np.minimum(face - .004, pointing), bed)
    height -= chipout * (.023 + .041 * corner)
    # Rare losses are keyed to a whole unit, with the old perimeter still legible.
    loose = smooth(.897, .99, rnd(unit, row, 29)) * smooth(-.075, .38, wear + .31 * mid + .27 * edge)
    absent = loose * smooth(.006, .047, seam)
    height -= absent * ((.079 if brick else .038) + .018 * chip)
    tone = .084 * (key - .5) - .165 * bed * wash - .042 * worn - .24 * absent
    return height, tone, bed, chipout, absent


def wall_layout(hall, x, y, z, nx, ny, nz, u, v, across, top, mid, chip, big, rain, vertex, edge):
    """Recover A's exact layer gates and its curved course coordinates."""
    soot, loss, dust = vertex.T
    bay = np.mod(y, 7.6) - 3.8
    crown = ((abs(nx) < .05) & (abs(nz) > .08) & (z > 1.099) & (z < 2.71)
             & (abs(bay) < 2.78) & (x < 12.01) & (x > -12.51) & (abs(y) < 15.21))
    if not hall:
        u = np.where(crown, x, u)
        v = np.where(crown, 3.18 * np.arctan2(bay, z + .48) + np.floor(y / 7.6) * 8, v)
    _, ph = sample("plaster_grey", u + .7, v, 5.9)
    _, gh = sample("concrete_board", u - 2.2, v + 3.1, 8.7)
    micro = mix(ph, gh, sat(.53 + big + .36 * mid))
    _, brick_tile = sample("brick_red", u + .5, v - .4, 7.5)
    wear = .56 * mid + .34 * chip + .19 * micro + .53 * big + .24 * loss + .27 * edge + .41 * soot
    if hall:
        head = x > 4.5
        deck = (x > -9.71) & (x < 2.51) & (y > -8.91) & (y < -2.59) & (z <= 1.325)
        pier = ((x < -10.785) | (x > 3.985)) & ~head
        span = np.where(x < 0, y + .375, y - .375)
        du = np.where(abs(x + 3.4) > 6.55, np.mod(span + 9.6, 3.2) - 1.6, np.mod(x + 5.2, 3.6) - 1.8)
        dz = z - 6.8
        radius = np.hypot(du, np.maximum(0, dz))
        frame = ((radius > .76) & (radius < 1.14) & (z > 1.24)
                 & (((y > 9.6) & (abs(x + 3.4) < 5)) | ((abs(x + 3.4) > 6.55)
                     & ((x < 0) | (y > 3) | (abs(y + 4.42) < 1.21)))) & ~head)
        cap = (((z > 9.23) & pier) | ((y > 9.5) & (z >= 9.97) & (np.mod(z - 10, 1.1) < .17))
               | (head & (z >= 3.29)))
        broken = ((~across) & (abs(y) < 9.57) & (abs(x + 3.4) > 6.57) & ~pier)
        broken |= (y < -9.6) & (y > -10.36) & (z > 1.3) & (abs(x + 3.4) < 6.53)
        broken |= (abs(nz) > .06) & (z > 1.5) & (y < .3) & ~pier
        broken &= ~head & ~deck & ~(frame & (abs(nz) < .98))
        foot = (z < 1.08) & ~deck
        dress = cap | ((z >= 1.08) & (z < 1.44)) | (pier & (z > 8.85)) | frame
        deck |= (z < .11) & head & top
        coat = ~pier & ~frame & ~cap & (z > 1.36) & ~dress & ~foot & ~broken & ~deck & (head | (y < -8.9))
        wear += .29 * smooth(-4, -10, y) * smooth(1, 7, z) + .12 * rain
        blast = sat(smooth(-8.8, -10, y) * smooth(.9, 4.6, z)
                    * smooth(6.6, 1.3, abs(x + 3.46) + .9 * mid))
        fracture = (blast + .48 * mid + .29 * chip + .16 * micro > .85) & ~dress
        angular = dist(np.arctan2(du, np.maximum(.001, dz)), np.pi / 13) * radius
        arch_joints = (frame & (dz > 0), angular, np.full_like(radius, 1))
        horizontal = np.where(z < 3.24, 3.25, np.where(z < 7.02, 7.03, np.where(z < 9.45, 9.43, 10.1)))
        under_ledge = np.exp(-np.maximum(horizontal - z, 0) / 1.7)
        overhead = smooth(.99, .32, abs(du + mid * .12)) * smooth(6.5, 7.26, z) * smooth(10.3, 7.68, z)
    else:
        head = (z > 3.26) & (abs(y) < 14.8)
        pier = (abs(bay) > 2.58) & (z <= 1.12) & (abs(y) < 15.2)
        broken = (((abs(nx) > .1) & (abs(x) < 11.99) & (y < 15.2) & ~head)
                  | ((abs(ny) > .94) & (z > 1.11) & (abs(y) < 15.22)))
        cap = (z > 4.22) | (head & (z > 5.04))
        foot = z < .55
        rib = dist(x + .65, 4.35)
        dress = cap | ((z >= .55) & (z < .9)) | ((z >= 2.6) & (x < -12.51))
        dress |= crown & (rib < .22) & (z > 1.17)
        deck = pier & top
        coat = ~pier & ~head & ~dress & ~foot & ~broken & ~deck & (y > 7.6) & (x > 3)
        wear += .21 * sat(.32 * mid + .32 * big + .38 * smooth(1.85, .25, rib))
        fracture = np.zeros_like(foot)
        vent = (np.minimum(np.hypot(x + 8, y - 3.8), np.hypot(x - 7.5, y + 3.8)) < .55) & (z > 2.65)
        vent_cap = (z > 5.04) | (abs(z - 3.11) < .165)
        theta = np.arctan2(y - np.where(x < 0, 3.8, -3.8), x - np.where(x < 0, -8, 7.5))
        u = np.where(vent & ~vent_cap, theta * (.46 * 5 / (2 * np.pi)), u)
        v = np.where(vent & ~vent_cap, z * .18 / .21, v)
        dress = (dress & ~vent) | (vent & vent_cap)
        arch_joints = (crown & (rib < .22), dist(v, .415), np.ones_like(v))
        under_ledge = np.exp(-np.maximum(2.69 - z, 0) / 1.1) * (1 - sat(nz))
        overhead = smooth(2.8, .36, np.minimum(np.hypot(x + 8, y - 3.8), np.hypot(x - 7.5, y + 3.8)))
    plaster_skin = coat * hblend(brick_tile, micro, sat(.85 - wear), .09)
    core = broken | fracture | ((wear > 1.09) & ~deck & ~dress)
    stone = (dress | foot | deck) & ~core
    plaster_skin *= ~core & ~stone
    brick = (~stone & ~core) * (1 - plaster_skin)
    return SimpleNamespace(u=u, v=v, stone=stone, granite=(foot | deck) & stone,
                           plaster=plaster_skin, core=core, brick=brick, arch=arch_joints,
                           ledge=under_ledge, soot=overhead)


# World-space centres on standing wall bays, exposed vault crowns and the service wall.
# The nearest compatible surface supplies the actual centre and tangent.
HALL_HITS = [
    (-10.9,-7.9,4.1,.56), (-11,-3.0,7.3,.47), (-11,1.3,4.5,.51),
    (-10.8,5.1,8.05,.41), (-11,8.8,3.8,.52), (-7.4,-10.0,3.85,.72),
    (0.2,-10.0,3.35,.58), (3.9,-5.7,5.25,.72), (4.0,3.8,7.7,.45),
    (-6.5,10,7.25,.51), (-2.15,10,4.4,.62), (1.3,10,9.0,.47),
]
VAULT_HITS = [
    (-10,-4,2.52,.62), (-4.2,-4.1,2.55,.47), (3.2,-3.9,2.56,.60),
    (8.5,3.8,2.57,.48), (-6.8,3.6,2.55,.57), (1.9,10.8,2.50,.72),
    (-10.9,11.0,2.54,.46), (9.63,-11.2,2.53,.61),
    (0.3,15.2,2.65,.42), (-7.36,15.2,3.01,.50), (7.2,-15.3,2.6,.47),
    (13.2,3.35,2.03,.54),
]
ROOF_HITS = [(-8.25,4.55,12.95,.31), (-7.95,6.53,13.8,.20),
             (-6.8,1.74,13.47,.36), (-4.34,.33,15.6,.33), (1.65,5.88,12.42,.39),
             (.06,2.52,13.6,.26)]


def strike_bank(g, centers, slot, vertical):
    directory = HERE.parent / g.asset / "geo"
    coords = np.load(directory / "pos.npy", mmap_mode="r")[::5, ::5]
    slots = np.load(directory / "slot.npy", mmap_mode="r")[::5, ::5]
    normal = np.load(directory / "nor.npy", mmap_mode="r")[::5, ::5]
    compatible = slots == slot
    if vertical:
        compatible &= abs(normal[:, :, 2]) < 88
    elif slot == 2:
        compatible &= (coords[:, :, 2] > 11.7) & (normal[:, :, 2] > 30)
    ref = coords[compatible]
    normals = normal[compatible].astype("f") / 127
    tree = cKDTree(ref)
    rng = np.random.default_rng(945)
    hits = []
    shells = []
    for i, (*location, radius) in enumerate(centers):
        _, ix = tree.query(location)
        center, n = ref[ix], normals[ix]
        tangent = np.array([n[1], -n[0], 0], np.float32)
        if np.linalg.norm(tangent) < .1:
            tangent[:] = 1, 0, 0
        tangent /= np.linalg.norm(tangent)
        bitangent = np.cross(n, tangent)
        bitangent /= np.linalg.norm(bitangent)
        shells.append((center, tangent, bitangent, radius, i))
        if slot == 2:
            continue
        tilt = rng.uniform(-.7, .7)
        for k in range(rng.integers(8, 14)):
            a = rng.uniform(.73, 2.5) * radius * rng.choice([-1, 1])
            b = tilt * a + rng.normal(0, .34)
            distance, j = tree.query(center + a * tangent + b * bitangent)
            if distance < .23 and n @ normals[j] > .60:
                hits.append((ref[j], tangent, bitangent, rng.uniform(.066, .185), -1))
    print(g.asset, "strike centres", [h[0].round(2).tolist() for h in shells], flush=True)
    return shells + hits


def fracture_mask(pos, hits):
    """Sparse settling cracks extend beyond selected impact floors."""
    cracks = np.zeros(len(pos), np.float32)
    for center, tangent, bitangent, radius, seed in hits:
        if seed < 0 or seed % 3:
            continue
        window = np.flatnonzero(np.max(abs(pos - center), axis=1) < 4.8)
        if not len(window):
            continue
        local = pos[window] - center
        near = abs(local @ np.cross(tangent, bitangent)) < .30
        ids = window[near]
        local = local[near]
        u, v = local @ tangent, local @ bitangent
        rng = np.random.default_rng(517 + seed)
        trace = fissure(u, v, -.19, -.1, rng.uniform(-2.95, -.29), 3.0 + radius,
                        .061, rng)
        cracks[ids] = np.maximum(cracks[ids], trace)
    return cracks


def copper_shapes(pos, normal, hits, chip):
    tear, lip = np.zeros((2, len(pos)), "f")
    for center, u, v, radius, i in hits:
        local = pos - center
        ids = np.flatnonzero(np.max(abs(local), axis=1) < radius * 2.4)
        local = local[ids]
        x, y = local @ u, local @ v
        plane = abs(local @ np.cross(u, v))
        angle = np.arctan2(y, x)
        distance = np.hypot(x, y * 1.6) / radius
        distance += (.13 * np.sin(angle * 3 + i) + .11 * np.cos(angle * 7 - i) + .18 * chip[ids])
        same = smooth(.18, .04, plane) * (normal[ids, 2] > .23)
        slit = pulse(y + .28 * x + .08 * chip[ids], .061) * smooth(radius * 1.85, .02, abs(x))
        tear[ids] = np.maximum(tear[ids], np.maximum(smooth(1.03, .55, distance), .83 * slit) * same)
        lip[ids] = np.maximum(lip[ids], pulse(distance - 1., .30) * same)
    return tear, lip


def refine(g, ids, slot, a, h, old_m, hits, roof_hits):
    pos, normal = g.pos[ids], g.nor[ids]
    x, y, z = pos.T
    nx, ny, nz = normal.T
    u, v, across, top = basis(x, y, z, nx, ny, nz)
    hall = g.asset == "hall"
    baked, edge = g.ao[ids], g.edge[ids]
    soot, _, dust = g.vcol[ids, :3].T
    noise = lambda size, seed, stretch=1: grain(x, y, z, size, seed, stretch)
    big = noise(5.4, 2) * .75 + noise(2.4, 13) * .45
    mid = noise(1.05, 16) * .75 + noise(.43, 8) * .48
    chip = noise(.14, 19) * .8 + noise(.087, 4) * .42
    streak = noise(.24, 41, 12) * .71 + noise(.115, 33, 16) * .54
    rain = smooth(.03, .61, streak + mid * .23)
    scale = noise(.32, 63)
    weather = noise(1.67, 69)
    pitfield = noise(.18, 83)
    worn = smooth(.18, .69, edge) * smooth(.28, .74, baked)
    up = smooth(.1, .9, nz)
    fields = mid, weather, chip, streak, worn
    h = h.copy()
    fresh, cuts, metal = np.zeros((3, len(x)), "f")
    dusting = up * smooth(-.18, .43, .48 * big + .61 * mid + .31 * scale + .28 * dust + .14 * worn)
    wet = smooth(.25, .65, .37 * rain + .28 * weather + .32 * (1 - baked)
                 + .42 * smooth(1.8, .1, z + .63 * mid) + .18 * scale)
    smoke = smooth(.18, .81, .82 * soot + .4 * weather + .17 * (1 - baked))
    dry = smooth(-.34, .52, .56 * mid + .60 * big + .42 * weather + .31 * scale - .32 * worn)
    r = mix(.565, .945, dry)
    stain = np.zeros_like(x)

    if slot == 0:
        wall = wall_layout(hall, x, y, z, nx, ny, nz, u, v, across, top, mid, chip, big,
                           rain, g.vcol[ids, :3], edge)
        u, v = wall.u, wall.v
        br, st, pl = wall.brick, wall.stone, wall.plaster
        core = wall.core
        bheight, tone, joint, nick, gone = courses(u, v, .46, .18, fields)
        sheight, shade, bed, spall, missing = courses(u, v, .91, .415, fields, kind="stone", custom=wall.arch)
        settled = (.62 + .48 * smooth(-.19, .40, weather + .62 * mid))
        h += br * settled * (1.30 * bheight + .006 * scale)
        h += st * (np.where(wall.granite, .72, 1.21) * sheight + .010 * scale)
        a *= (1 + br * tone + st * shade)[:, None]
        cuts = np.maximum(br * (joint * .65 + gone), st * bed * .83)
        fresh = np.maximum(br * nick, st * (spall + missing * .36))
        # Pitted lime, flaky brick fireskin and more resistant granite.
        substrate = br * .70 + st * np.where(wall.granite, .34, 1) + core * .78
        pit = smooth(.12, .43, pitfield + .32 * scale) * smooth(-.21, .22, weather + .62 * mid)
        flake = smooth(.26, .39, .56 * scale + .47 * pitfield + .39 * chip + .53 * weather + .19 * mid)
        arris_chip = worn * smooth(.05, .39, .55 * pitfield + .43 * scale + .4 * chip + .3 * weather)
        h -= (.037 * pit + .025 * flake) * substrate + .054 * arris_chip
        h += core * (.027 * scale + .021 * pitfield)
        cuts = np.maximum(cuts, (.52 * pit + .42 * flake) * substrate)
        fresh = np.maximum(fresh, (.24 * flake + .78 * arris_chip) * substrate)
        # Recessed mortar shows through the original lime boundary.
        torn = 4 * pl * (1 - pl)
        web = np.minimum(dist(u + .31 * v + .14 * scale, .68), dist(v - .42 * u + .17 * mid, .82))
        craze = pulse(web, .051) * smooth(.06, .48, .61 * weather + .43 * scale + .26 * mid) * pl
        h += pl * (.018 + .027 * mid + .027 * scale) - .024 * torn - .024 * craze
        fresh = np.maximum(fresh, .56 * torn)
        cuts = np.maximum(cuts, .73 * craze + .42 * torn)
        scuff = wall.granite * smooth(-.08, .42, weather + .57 * mid + .41 * scale)
        score = scuff * pulse(dist(v + .43 * u + .09 * chip, .36), .047)
        h -= .017 * score
        a *= (1 + .068 * score - .076 * pit * substrate - .056 * craze)[:, None]
        r = mix(r, .275 + .127 * dry + .241 * scuff, wall.granite)
        # Mortar and burnt fragments stay chalky. Intact courses vary from hard-fired to dry.
        r = mix(r, .915 + .048 * dry, np.maximum(pl * .82, core * .73))
        seep = rain * wall.ledge * (1 - .68 * up)
        wet = np.maximum(wet, smooth(.18, .78, seep + .21 * weather + .13 * (1 - baked)))
        smoke = np.maximum(smoke, .78 * wall.soot * smooth(-.25, .33, mid + .45 * weather))
        stain = .087 * seep
        if hits:
            cut, pale, black, _ = impacts(SimpleNamespace(pos=pos), hits, np.ones(len(x), bool), scale * .73, chip * .81)
            fissures = fracture_mask(pos, hits)
            bowls = smooth(.052, .168, cut)
            h *= 1 - .62 * bowls
            h -= .74 * cut + .044 * fissures
            # Keep ragged brick-red spall around the holes without a pale halo.
            fresh = np.maximum(fresh, .69 * pale)
            cuts = np.maximum(cuts, .75 * black + .77 * fissures)
            a *= (1 - .13 * bowls)[:, None]
    elif slot == 1:
        floor = (abs(z - .1) < .01) & top if hall else np.zeros(len(x), bool)
        plank = (((abs(x + 1.6) < .61) & (abs(y + 3.8) < 2.9)
                  | (abs(x + 7.61) < .86) & (abs(y - 11.4) < 2.9))
                 & (abs(z - 1.46) < .05)) if not hall else np.zeros(len(x), bool)
        debris = ~(floor | plank)
        r = .893 + .071 * dry
        body = smooth(-.04, .25, scale + .43 * chip + .38 * weather)
        flakes = smooth(.16, .37, pitfield + .45 * chip + .37 * scale)
        h += debris * (.040 * scale + .052 * pitfield + .027 * flakes - .039 * body)
        cuts = debris * body * .45
        fresh = debris * np.maximum(.52 * flakes, .72 * worn)
        height, tone, joint, nick, gone = courses(u, v, .63, .36, fields, kind="stone")
        h += floor * .76 * height
        a *= (1 + floor * tone)[:, None]
        cuts = np.maximum(cuts, floor * joint * .82)
        fresh = np.maximum(fresh, floor * nick)
        r = mix(r, .55 + .26 * dry, floor)
        split = plank * pulse(dist(x + .026 * streak, .22), .047) * smooth(-.18, .38, mid + .4 * chip)
        h -= .033 * split
        cuts = np.maximum(cuts, .79 * split)
    elif not hall:
        floor = (z < .14) & top
        horizontal = top & (floor | (z > 2.65))
        tu = np.where(horizontal, x, np.where(across, y, x)) + .08
        tv = np.where(horizontal, y, z) + .04
        _, ph = sample("plaster_grey", u + .7, v, 5.9)
        _, gh = sample("concrete_board", u - 2.2, v + 3.1, 8.7)
        micro = mix(ph, gh, sat(.53 + big + .36 * mid))
        unit, dx, dy = original.grid(tu, tv, .38, .38)
        face = smooth(.001, .029, np.minimum(dx, dy) + .005 * chip)
        damage = .52 * big + .45 * mid + .21 * chip + .57 * edge + .51 * unit + .11 * micro + .12 * sat(nz)
        intact = hblend(gh, face * .38, sat(.974 - damage), .11)
        height, tone, bed, chipped, missing = courses(tu, tv, .38, .38, fields, phase=0, kind="tile")
        line = dist(tu * .92 + tv + .065 * scale, .97)
        fissure_tile = intact * pulse(line, .053) * smooth(.06, .49, weather + .49 * mid + .37 * unit) * face
        h += intact * (1.15 * height + .012 * scale) - .027 * fissure_tile
        h -= .021 * (4 * intact * (1 - intact)) + (1 - intact) * (.019 * pitfield + .013 * scale)
        fresh = np.maximum(intact * chipped, .58 * (4 * intact * (1 - intact)))
        cuts = intact * (.79 * bed + .76 * fissure_tile + .48 * missing)
        a *= (1 + intact * tone - .09 * fissure_tile)[:, None]
        a = mix(a, rgb(111, 102, 87), intact * missing * .48)
        polish = smooth(-.27, .44, .65 * weather + .56 * mid + .32 * scale - .27 * worn)
        glaze = intact * face * (1 - missing)
        r = mix(.89 + .055 * dry, .255 + .36 * polish + .11 * fissure_tile, glaze)
        wet = np.maximum(wet, floor * smooth(.0, .41, mid + .48 * big + .48 * (1 - baked)))
        wet *= 1 - .46 * glaze
    elif slot == 2:
        cx = np.where(x < -3.6, -6.6, -.6).astype("f")
        kettle = (np.hypot(x - cx, y + 5.7) < 2.24) & (z > 1.3) & (z < 11.63)
        lantern = z > 15.24
        uu = np.where(kettle, np.arctan2(y + 5.7, x - cx) * (8 / np.pi), np.where(lantern, u, y))
        vv = np.where(kettle, z, np.where(lantern, v, abs(x + 3.4) * 1.23))
        col = np.floor(uu / .8)
        lapcoord = vv + .63 * col
        seam = dist(uu, .8)
        endlap = dist(lapcoord, 2.24)
        lip = pulse(np.mod(uu, .80) - .071, .092)
        lift = lip * smooth(-.2, .40, weather + .48 * mid + .38 * scale)
        end = pulse(endlap, .093) * ~kettle
        rolled = np.minimum.reduce([abs(z - 1.76), abs(z - 4.39), abs(z - 5.3)])
        bolt = np.hypot(dist(uu - .122, .80), np.where(kettle, rolled, endlap + .045))
        boss = pulse(bolt, .086) * (kettle | (lantern & (z < 16.7)))
        lap = np.maximum(pulse(seam, .051), end * .64)
        warp = vv + .28 * uu + .34 * scale
        dent = smooth(.13, .57, .68 * scale + .52 * weather + .46 * chip) * (.75 + .25 * np.sin(warp * 3.8))
        pan = smooth(.02, .38, seam) * smooth(-.32, .45, weather + .58 * mid)
        h += .045 * lift + .022 * end + .038 * boss - .026 * lap - .068 * dent - .047 * pan
        h += .012 * scale + .008 * pitfield
        tear, curl = copper_shapes(pos, normal, roof_hits, chip)
        h += .063 * curl - .15 * tear
        cuts = .56 * lap + .94 * tear + .25 * dent
        a *= (1 + .073 * lift + .075 * boss - .83 * tear - .095 * lap - .064 * dent)[:, None]
        a = mix(a, rgb(126, 78, 51), .28 * curl * smooth(.14, .65, old_m + .43 * curl))
        patina = smooth(.22, .62, .67 - old_m + .15 * weather)
        rubbing = smooth(-.04, .47, weather + .31 * scale + .4 * boss + .31 * worn)
        film = np.maximum(smoke * .91, dusting * .86)
        metal = (old_m > np.where(kettle, .49, .405)) & (film < .45) & (tear < .14)
        # Preserve A's copper/patina boundary and reserve smoother response for exposed surfaces.
        r = mix(.60 + .19 * dry + .08 * patina, .355 + .25 * dry - .079 * rubbing, metal)
        r = mix(r, .91, tear)
        dusting *= .45
        wet *= .44
    else:
        # Beam coordinate follows the major axis of each exposed truss web.
        along = np.where(across, y, x)
        height = z - .12 * along
        flange = pulse(dist(height + .05 * scale, .37), .076) * smooth(-.19, .45, weather + .6 * scale)
        pin = np.hypot(dist(along + .03, 1.35), dist(height + .095, .54))
        rivet = pulse(pin, .084) * smooth(-.31, .29, weather + .31 * mid)
        oxide = smooth(.04, .46, .59 * mid + .43 * pitfield + .44 * weather + .27 * chip)
        scale_edge = pulse(oxide - .55, .28) * .71
        h += .067 * flange + .061 * rivet - .039 * oxide - .031 * scale_edge + .016 * scale
        cuts = .57 * scale_edge + .32 * oxide
        a *= (1 + .092 * flange + .072 * rivet - .122 * scale_edge)[:, None]
        metal = ((old_m > .66 - .12 * np.maximum(flange, rivet)) & (oxide < .34)
                 & (smoke < .47) & (dusting < .41))
        r = mix(.64 + .28 * dry, .34 + .22 * dry, metal)
        wet *= .61

    # Chalk follows cavities and broken surfaces; moving light separates dry and damp materials.
    cuts = sat(cuts)
    r = mix(r, .943 + .041 * dry, np.maximum(.81 * cuts, .92 * smoke))
    r = mix(r, .385 + .12 * dry, wet * (1 - .85 * cuts))
    r = mix(r, .937, .89 * dusting * (1 - wet))
    r = mix(r, .931 + .048 * dry, smooth(.18, .83, fresh))
    a *= (1 - .165 * cuts - .063 * wet - .047 * smoke - stain + .053 * weather)[:, None]
    if slot < 2 or not hall:
        color = luma(a)
        # Use the local material colour for fresh fracture rather than a common white chip.
        a = mix(a, a * .78 + (.072 + .16 * color + .016 * scale)[:, None],
                sat(fresh) * np.where(slot == 0, .71, .59))
        a = mix(a, rgb(141, 130, 110), .115 * dusting)
    return np.clip(a, .045, .87), h, np.clip(r, .25, .986), metal


def calibrate_height(g, height, target):
    """Set relief strength on a regular sample using the exporter's slope curve."""
    field = g.field(height)
    y, x = np.where(g.mask[1:-1:4, 1:-1:4])
    y, x = y * 4 + 1, x * 4 + 1
    center = field[y, x]
    metres = g._mpt[y, x]

    def derivative(forward, backward):
        ahead, behind = g.mask[forward], g.mask[backward]
        a = np.where(ahead, field[forward] - center, 0)
        b = np.where(behind, center - field[backward], 0)
        return (a + b) / (np.maximum(ahead.astype("f") + behind, 1) * metres)

    dx = derivative((y, x + 1), (y, x - 1))
    dy = derivative((y + 1, x), (y - 1, x))
    slope = np.hypot(dx, dy)
    low, high = 0., 1.25
    for _ in range(12):
        strength = (low + high) / 2
        if (1.4 * np.tanh(slope * strength / 1.4)).mean() < target:
            low = strength
        else:
            high = strength
    height *= strength
    print(g.asset, "relief strength", round(strength, 3), flush=True)


def report(g):
    def read(variant, channel):
        return cv2.imread(str(HERE.parent / g.asset / "out" / f"{variant}_{channel}.png"), -1)
    for variant in ("A", "A2" if g.size == 4096 else "A2_study"):
        NORMAL = read(variant, "N")
        BASE = read(variant, "BC")
        RAOM = read(variant, "RAOM")
        if NORMAL.shape[0] != g.size:
            k = NORMAL.shape[0] // g.size
            NORMAL, BASE, RAOM = [a[k//2::k,k//2::k] for a in (NORMAL, BASE, RAOM)]
        assert all(image.dtype == np.uint8 and image.shape == (g.size, g.size, 3)
                   for image in (NORMAL, BASE, RAOM))
        n = NORMAL[g.mask].astype("f") / 127.5 - 1
        slope = np.hypot(n[:, 1], n[:, 2]) / n[:, 0]
        lum = luma(BASE[g.mask][:, ::-1].astype("f") / 255)
        packed = RAOM[g.mask][:, ::-1]
        print(g.asset, variant, "slope", round(float(slope.mean()), 4),
              "slope p50/p95", np.percentile(slope, (50, 95)).round(3),
              "luma p5/p50/p95/max", np.percentile(lum, (5, 50, 95, 100)).round(3),
              "rough p5/p50/p95", np.percentile(packed[:, 0] / 255, (5, 50, 95)).round(3),
              "AO mean", round(float(packed[:, 1].mean()/255), 3),
              "bare", round(float(np.mean(packed[:, 2] == 255)), 4), flush=True)
        for slot in np.unique(g.slot):
            mask = g.slot == slot
            print("  slot", slot, "slope", round(float(slope[mask].mean()), 3),
                  "rough", np.percentile(packed[mask, 0] / 255, (5, 95)).round(3),
                  "bare", round(float(np.mean(packed[mask, 2] == 255)), 4), flush=True)
        if variant != "A":
            assert np.max(abs(np.einsum("ij,ij->i", n, n) - 1)) < .015
            assert .21 <= slope.mean() <= .27
            assert np.percentile(lum, 95) <= .52 and np.max(lum) <= .55
            assert set(np.unique(packed[:, 2])).issubset({0, 255})
            assert not np.any(packed[g.slot < 2 if g.asset == "hall" else g.slot >= 0, 2])
            assert np.all(packed[:, 1] / 255 <= g.ao + .0021)


def paint(asset, size):
    start = time.monotonic()
    g = Geo(asset, size)
    hall = asset == "hall"
    hits = strike_bank(g, HALL_HITS if hall else VAULT_HITS, 0, hall)
    roof = strike_bank(g, ROOF_HITS, 2, False) if hall else []
    k = 4096 // size
    a = cv2.imread(str(HERE.parent / asset / "out" / "A_BC.png"))[k//2::k,k//2::k][g.mask]
    out = np.empty((len(g.pos), 6), "f")
    for slot in np.unique(g.slot):
        region = np.flatnonzero(g.slot == slot)
        for ids in np.array_split(region, (len(region) + 399999) // 400000):
            _, (_, h, _, m, _) = next(original.paint(g, slot, ids))
            c = a[ids, ::-1].astype("f") / 255
            c, h, r, m = refine(g, ids, slot, c, h, m, hits, roof)
            out[ids, :3] = c
            out[ids, 3] = h
            out[ids, 4] = r
            out[ids, 5] = m
        print(asset, "slot", slot, "seconds", round(time.monotonic() - start, 1), flush=True)
    del a
    calibrate_height(g, out[:, 3], .241 if hall else .251)
    # Gate cavity pass compares both sides of each texel, preserving the baked AO.
    ao = cavity(g, out[:, 3], g.ao)
    out[:, :3] *= (1 - .035 * (1 - ao / np.maximum(.01, g.ao)))[:, None]
    lum = luma(out[:, :3])
    high = np.maximum(lum - .418, 0)
    target = lum - high + .129 * (1 - np.exp(-high / .157))
    out[:, :3] *= (target / np.maximum(lum, .001))[:, None]
    name = "A2" if size == 4096 else "A2_study"
    g.save(name, out[:, :3], out[:, 3], out[:, 4], out[:, 5], ao=ao,
           max_slope=1.4, name="Spree Maltworks A2")
    del out
    report(g)


if __name__ == "__main__":
    size = int(sys.argv[1]) if len(sys.argv) > 1 else 4096
    assets = sys.argv[2].split(",") if len(sys.argv) > 2 else ("hall", "vaults")
    assert size in (2048, 4096) and set(assets) <= {"hall", "vaults"}
    original.ppm = round(size / 72)
    original.variants = [0]
    original.pal = [[rgb(*color) for color in row] for row in original.colors]
    for asset in assets:
        paint(asset, size)
