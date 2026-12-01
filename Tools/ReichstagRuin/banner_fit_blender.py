"""Fit the Shield banners to the Reichstag kit Assembly (Blender frame, metres) and check clearance at vertex level.
Run: Blender5 -b SM_RT_Kit.blend --python fit.py -- <out.json>
"""
import bpy, json, math, sys
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree

OUT = sys.argv[sys.argv.index('--') + 1]
BANNERS_BLEND = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/BerlinReichstagBase/Banners/SM_ShieldBanners.blend'
ROD_OVERHANG = 0.25
W = {'Drape': 9.5, 'Portico': 3.4, 'Block': 3.8, 'Turret': 2.2}
H = {'Drape': 10.5, 'Portico': 9.5, 'Block': 15.0, 'Turret': 13.5}
MARGIN = 0.06          # cloth back to the frontmost masonry
EMBED = 0.02           # bracket wall plate sunk into the wall

# ---- kit BVH (Assembly, world space)
kv, kp, kname = [], [], []
for o in bpy.data.collections['Assembly'].all_objects:
    if o.type != 'MESH':
        continue
    off = len(kv)
    mw = o.matrix_world
    kv += [mw @ v.co for v in o.data.vertices]
    for p in o.data.polygons:
        kp.append([off + i for i in p.vertices])
        kname.append(o.name)
KIT = BVHTree.FromPolygons(kv, kp)
print('kit verts', len(kv), 'polys', len(kp))

# ---- banner meshes
with bpy.data.libraries.load(BANNERS_BLEND) as (src, dst):
    dst.meshes = [n for n in src.meshes if n.startswith('SM_ShieldBanner_')]
MESH = {m.name.replace('SM_ShieldBanner_', ''): m for m in dst.meshes}
print('banner meshes', list(MESH))


def cloth_back(var):
    me = MESH[var]
    ys = [me.vertices[i].co.y for p in me.polygons if p.material_index == 0 for i in p.vertices]
    return max(ys), min(ys)


def ray(o, d, dist=50.0):
    hit = KIT.ray_cast(Vector(o), Vector(d).normalized(), dist)
    return hit  # (loc, normal, index, dist) or Nones


def top_along(xs, y, z0=45.0):
    tops = []
    for x in xs:
        loc, n, i, dd = ray((x, y, z0), (0, 0, -1), 60)
        tops.append(loc.z if loc else None)
    return tops


def frontmost(x0, x1, z0, z1, y_start, step=0.05):
    """Smallest y hit (front = -Y) over the footprint, rays toward +Y from y_start."""
    best, where = 1e9, None
    nx, nz = max(2, int((x1 - x0) / step) + 1), max(2, int((z1 - z0) / step) + 1)
    for ix in range(nx):
        x = x0 + (x1 - x0) * ix / (nx - 1)
        for iz in range(nz):
            z = z0 + (z1 - z0) * iz / (nz - 1)
            loc, n, i, dd = ray((x, y_start, z), (0, 1, 0), 30)
            if loc and loc.y < best:
                best, where = loc.y, (round(x, 2), round(z, 2), kname[i])
    return best, where


def banner_world(var, rod, s, yaw_deg=0.0):
    return Matrix.Translation(rod) @ Matrix.Rotation(math.radians(yaw_deg), 4, 'Z') @ Matrix.Scale(s, 4)


def check(var, M, label):
    me = MESH[var]
    vs = [M @ v.co for v in me.vertices]
    polys = [list(p.vertices) for p in me.polygons]
    bt = BVHTree.FromPolygons(vs, polys)
    ov = bt.overlap(KIT)
    # min distance of cloth verts and iron verts to the kit
    dcl, dir_ = 1e9, 1e9
    cloth_idx = set(i for p in me.polygons if p.material_index == 0 for i in p.vertices)
    worst = None
    for i, v in enumerate(vs):
        loc, n, fi, d = KIT.find_nearest(v, 3.0)
        if d is None:
            continue
        if i in cloth_idx:
            if d < dcl:
                dcl, worst = d, (tuple(round(c, 2) for c in v), kname[fi])
        else:
            dir_ = min(dir_, d)
    zs = [v.z for i, v in enumerate(vs) if i in cloth_idx]
    hem = min(zs)
    # ground under the hem: lowest cloth row, rays down
    xs_hem = [v.x for i, v in enumerate(vs) if i in cloth_idx and v.z < hem + 0.05]
    ys_hem = [v.y for i, v in enumerate(vs) if i in cloth_idx and v.z < hem + 0.05]
    gz = -1e9
    for x, y in zip(xs_hem[::5], ys_hem[::5]):
        loc, n, fi, d = ray((x, y, hem - 0.01), (0, 0, -1), 40)
        if loc:
            gz = max(gz, loc.z)
    return {'overlaps': len(ov), 'overlap_objs': sorted(set(kname[j] for _, j in ov)), 'cloth_min_dist': round(dcl, 3),
            'cloth_worst': worst, 'iron_min_dist': round(dir_, 3), 'hem_z': round(hem, 2),
            'kit_below_hem_z': round(gz, 2) if gz > -1e8 else None}


def brackets(var, rod, s, yaw_deg, nominal_wall_dir=(0, 1, 0)):
    """Two brackets 0.12 m inside the finials; length = distance to the frontmost wall surface over the plate."""
    half = (W[var] / 2 + ROD_OVERHANG - 0.12) * s
    R = Matrix.Rotation(math.radians(yaw_deg), 3, 'Z')
    side = R @ Vector((1, 0, 0))
    back = R @ Vector(nominal_wall_dir)
    out = []
    for sgn in (-1, 1):
        p = Vector(rod) + side * (sgn * half)
        dists = []
        for dz in (0.08, 0.0, -0.15, -0.3, -0.4):
            for dx in (-0.1, 0.0, 0.1):
                o = p + Vector((0, 0, dz)) + side * dx
                loc, n, fi, d = ray(o, back, 4.0)
                dists.append(d if d is not None else 99)
        L = min(dists)
        far = max(d for d in dists if d < 98) if any(d < 98 for d in dists) else 99
        out.append({'pos': tuple(round(c, 4) for c in p), 'len': round(L + EMBED, 3), 'plate_far_gap': round(far - L, 3)})
    return out


def bracket_check(b, yaw_deg):
    yaw_deg = b.get('yaw', yaw_deg)
    me = MESH['Bracket']
    M = Matrix.Translation(b['pos']) @ Matrix.Rotation(math.radians(yaw_deg), 4, 'Z') @ Matrix.Diagonal((1, b['len'], 1, 1))
    vs = [M @ v.co for v in me.vertices]
    bt = BVHTree.FromPolygons(vs, [list(p.vertices) for p in me.polygons])
    ov = bt.overlap(KIT)
    # overlaps are expected only for the wall plate (local y > 0.9)
    bad = 0
    loc_y = [v.co.y for v in me.vertices]
    for i, j in ov:
        p = me.polygons[i]
        if max(loc_y[k] for k in p.vertices) < 0.9:
            bad += 1
    return {'overlaps': len(ov), 'non_plate_overlaps': bad}


results = {}
ARGS = json.loads(sys.argv[sys.argv.index('--') + 2]) if len(sys.argv) > sys.argv.index('--') + 2 else {}


def tower_block(tag, cx, cy, offsets, s, half=8.2, drop=1.0, rod_z=None):
    face_y = cy - half
    var = 'Block'
    back_hi, back_lo = cloth_back(var)
    res = []
    for off in offsets:
        xc = cx + off
        w_rod = (W[var] / 2 + ROD_OVERHANG + 0.15) * s
        xs = [xc - w_rod + i * (2 * w_rod) / 40 for i in range(41)]
        tops = top_along(xs, face_y + 0.7)
        low = min(t for t in tops if t is not None)
        rz = rod_z if rod_z is not None else low - drop
        hem = rz - H[var] * s - 0.03
        fy, where = frontmost(xc - W[var] / 2 * s - 0.05, xc + W[var] / 2 * s + 0.05, hem, rz, face_y - 4)
        ry = fy - back_hi * s - MARGIN
        rod = Vector((xc, ry, rz))
        M = banner_world(var, rod, s)
        c = check(var, M, tag)
        br = brackets(var, rod, s, 0.0)
        bc = [bracket_check(b, 0.0) for b in br]
        res.append({'var': var, 'rod': tuple(round(v, 4) for v in rod), 'scale': s, 'yaw': 0.0, 'lowest_top': round(low, 2),
                    'top_samples': [round(t, 2) if t else None for t in tops[::5]], 'frontmost_y': round(fy, 3), 'front_where': where,
                    'check': c, 'brackets': br, 'bracket_checks': bc})
    results[tag] = res


# --- Drape and portico (portico piece at (0,-35))
PY = -35.0
def portico_banner(tag, var, x, z, s, y_min=None):
    back_hi, _ = cloth_back(var)
    hem = z - H[var] * s - 0.03
    fy, where = frontmost(x - W[var] / 2 * s - 0.05, x + W[var] / 2 * s + 0.05, hem, z, PY - 15)
    ry = fy - back_hi * s - MARGIN
    if y_min is not None:
        ry = min(ry, y_min)
    rod = Vector((x, ry, z))
    M = banner_world(var, rod, s)
    br = brackets(var, rod, s, 0.0)
    return {'var': var, 'rod': tuple(round(v, 4) for v in rod), 'scale': s, 'yaw': 0.0, 'frontmost_y': round(fy, 3),
            'front_where': where, 'check': check(var, M, tag), 'brackets': br,
            'bracket_checks': [bracket_check(b, 0.0) for b in br]}


results['drape'] = [portico_banner('drape', 'Drape', 0.0, 21.3, 1.0)]
results['portico'] = [portico_banner('portico', 'Portico', x, 17.6, s) for x, s in ((-11.9, 0.9), (-7.4, 1.0), (7.4, 1.0), (11.9, 0.9))]

# --- towers
tower_block('block_mid', -43.5, -27.5, (-3.4, 3.4), 1.0, rod_z=ARGS.get('mid_z'))
tower_block('block_low', 43.5, -27.5, tuple(ARGS.get('low_off', (-3.4, 3.4))), ARGS.get('low_s', 0.8), rod_z=ARGS.get('low_z'))

# --- tall-tower turrets: report the corner turret tops for the turret banner
for name, (cx, cy) in {'tall_FR': (-35.3, 19.3), 'tall_FL': (-51.7, 19.3)}.items():
    t = top_along([cx], cy, 50)[0]
    print('turret', name, 'top', t)


def radial_brackets(var, rod, s, yaw_deg, centre):
    half = (W[var] / 2 + ROD_OVERHANG - 0.12) * s
    R = Matrix.Rotation(math.radians(yaw_deg), 3, 'Z')
    side = R @ Vector((1, 0, 0))
    out = []
    for sgn in (-1, 1):
        p = Vector(rod) + side * (sgn * half)
        d = Vector((centre.x - p.x, centre.y - p.y, 0)).normalized()
        th = math.degrees(math.atan2(-d.x, d.y))
        perp = Vector((d.y, -d.x, 0))
        dists = []
        for dz in (0.08, 0.0, -0.15, -0.3, -0.4):
            for dx in (-0.1, 0.0, 0.1):
                loc, n, fi, dd = ray(p + Vector((0, 0, dz)) + perp * dx, d, 4.0)
                dists.append(dd if dd is not None else 99)
        L = min(dists)
        out.append({'pos': tuple(round(c, 4) for c in p), 'len': round(L + EMBED, 3), 'plate_far_gap': round(max(dists) - L, 3), 'yaw': round(th, 2)})
    return out


def turret(tag, cx, cy, r, rod_z, s, yaw=0.0):
    var = 'Turret'
    back_hi, _ = cloth_back(var)
    hem = rod_z - H[var] * s - 0.03
    R = Matrix.Rotation(math.radians(yaw), 3, 'Z')
    fwd = R @ Vector((0, -1, 0))
    # front-most surface along the banner's back direction over its footprint (in the rotated frame)
    side = R @ Vector((1, 0, 0))
    best = 1e9
    where = None
    for ix in range(31):
        a = -W[var] / 2 * s - 0.05 + ix * (W[var] * s + 0.1) / 30
        for iz in range(int((rod_z - hem) / 0.1) + 1):
            z = hem + iz * 0.1
            o = Vector((cx, cy, z)) + fwd * 6 + side * a
            loc, n, fi, d = ray(o, -fwd, 12)
            if loc is not None:
                dist_front = (loc - Vector((cx, cy, z))).dot(fwd)
                if -dist_front < best:
                    best, where = -dist_front, (round(a, 2), round(z, 2), kname[fi])
    # best = -(how far in front of the centre the frontmost surface is)
    standoff = -best + back_hi * s + MARGIN
    rod = Vector((cx, cy, rod_z)) + fwd * standoff
    M = banner_world(var, rod, s, yaw)
    br = radial_brackets(var, rod, s, yaw, Vector((cx, cy, 0)))
    results[tag] = [{'var': var, 'rod': tuple(round(v, 4) for v in rod), 'scale': s, 'yaw': yaw, 'standoff_from_centre': round(standoff, 3),
                     'front_where': where, 'check': check(var, M, tag), 'brackets': br,
                     'bracket_checks': [bracket_check(b, b['yaw']) for b in br]}]


TURRET = ARGS.get('turret', {})
turret('turret', TURRET.get('cx', -35.3), TURRET.get('cy', 19.3), 1.5, TURRET.get('z', 31.0), TURRET.get('s', 1.0), TURRET.get('yaw', 0.0))

json.dump(results, open(OUT, 'w'), indent=1)
for k, v in results.items():
    for b in v:
        c = b['check']
        print(k, b['var'], 'rod', b['rod'], 's', b['scale'], '| ov', c['overlaps'], c['overlap_objs'], 'clothmin', c['cloth_min_dist'], c['cloth_worst'],
              'ironmin', c['iron_min_dist'], 'hem', c['hem_z'], 'below', c['kit_below_hem_z'])
        print('    front', b.get('front_where'), 'tops', b.get('top_samples'), '| brackets', [(x['len'], x['plate_far_gap']) for x in b['brackets']], b['bracket_checks'])
