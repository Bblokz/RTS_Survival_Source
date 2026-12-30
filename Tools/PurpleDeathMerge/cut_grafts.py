"""Cut the Crawler graft from model records using only Python 3."""
from collections import Counter, defaultdict
from hashlib import sha256
import json
from math import atan2, cos, dist, exp, isfinite, pi, radians, sin, sqrt
from pathlib import Path
import struct
import sys
import zlib

ROOT = next(p for p in Path(__file__).resolve().parents if (p / "RTS_Survival.uproject").is_file())
RECORDS = ROOT / "Saved/PurpleFaction/units/models/Meshes"
WORK = ROOT / "Saved/PurpleFaction/merge/agents/graft"
HEAD_COUNTS = (2912, 1510, 512, 277)
PIVOT = (0, 0, 124)
IMPORT_LEVELS = (1, 2, 3)
SCREEN_SIZES = (1.0, .020, .01165)
LOD_SLOTS = ((0, 1), (2,), (2,))
LOD_BUDGETS = (2000, 750, 180)
ATLAS_SIZE = 128
PANE_TILE = 24
PANE_MARGIN = 3
HOSTS = {"Ram": (-108, -45, 130), "QuillWalker": (-58, -83, 170)}


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def mul(a, b):
    return tuple(x * b for x in a)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    x, y, z = a
    u, v, w = b
    return y * w - z * v, z * u - x * w, x * v - y * u


def unit(v):
    return mul(v, 1 / sqrt(dot(v, v)))


def key(p):
    return tuple(round(x, 4) for x in p)


def bounds(points):
    axes = list(zip(*points))
    return [key(map(f, axes)) for f in (min, max)]


def record(name):
    raw = (RECORDS / (name + ".json")).read_bytes()
    return json.loads(raw), sha256(raw).hexdigest()


def select(model, level, bone, slots):
    i = next(i for i, b in enumerate(model["bones"]) if b["name"] == bone)
    slot_ids = {model["slots"].index(slot) for slot in slots}
    weights = [sum(w for k, w in row if k == i) for row in level["w"]]
    return [(triangle, slot) for triangle, slot in zip(level["t"], level["s"])
            if slot in slot_ids and sum(weights[v] for v in triangle) >= 1.5]


def islands(level, faces):
    touching = defaultdict(list)
    for i, (face, _) in enumerate(faces):
        for v in face:
            touching[key(level["p"][v])].append(i)
    unseen = set(range(len(faces)))
    while unseen:
        start = min(unseen)
        unseen.remove(start)
        island = [start]
        for i in island:
            for v in faces[i][0]:
                for j in touching[key(level["p"][v])]:
                    if j in unseen:
                        unseen.remove(j)
                        island.append(j)
        yield [faces[i] for i in island]


def vertex(level, v, horn=0, side=0):
    return (tuple(level["p"][v]), tuple(level["n"][v]), tuple(level["uv"][v]),
            (horn, max(side, 0), max(-side, 0), 1))


def crossing(a, b, z):
    t = (z - a[0][2]) / (b[0][2] - a[0][2])
    p, n, uv, color = (add(x, mul(sub(y, x), t)) for x, y in zip(a, b))
    return p[:2] + (z,), unit(n), uv, color


def clip(triangles, z, keep_above):
    result = []
    for face in triangles:
        polygon = []
        for a, b in zip(face, face[1:] + face[:1]):
            inside_a = a[0][2] >= z if keep_above else a[0][2] <= z
            inside_b = b[0][2] >= z if keep_above else b[0][2] <= z
            if inside_a:
                polygon.append(a)
            if inside_a != inside_b:
                polygon.append(crossing(a, b, z))
        result.extend((polygon[0], polygon[i - 1], polygon[i]) for i in range(2, len(polygon)))
    return result


def orient(a, b, c):
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def triangulate(loop):
    """Keep the original directed rim, including concave cuts."""
    loop = list(loop)
    sign = 1 if sum(orient(loop[0], a, b) for a, b in zip(loop[1:], loop[2:])) > 0 else -1
    while len(loop) > 3:
        for i, b in enumerate(loop):
            a, c = loop[i - 1], loop[(i + 1) % len(loop)]
            if sign * orient(a, b, c) <= 1e-8:
                continue
            if any(all(sign * orient(p, q, d) >= -1e-8 for p, q in ((a, b), (b, c), (c, a)))
                   for d in loop if d not in (a, b, c)):
                continue
            yield a, b, c
            loop.pop(i)
            break
        else:
            raise ValueError(f"Cannot triangulate rim at {loop[0]}")
    yield tuple(loop)


def cap(triangles, z, horn=0, side=0):
    edges = Counter((key(a[0]), key(b[0])) for tri in triangles
                    for a, b in zip(tri, tri[1:] + tri[:1]))
    boundary = [(b, a) for (a, b), count in edges.items()
                if count == 1 and not edges[b, a] and a[2] == b[2] == z]
    links = dict(boundary)
    if len(links) != len(boundary) or set(links) != set(links.values()):
        raise ValueError(f"Non-manifold slice at Z={z}")
    faces = []
    while links:
        start = point = min(links)
        loop = []
        while point in links:
            loop.append(point)
            point = links.pop(point)
        if point != start or len(loop) < 3:
            raise ValueError(f"Open rim at {start}")
        for a, b, c in triangulate(loop):
            # The records mirror Y relative to the Blender triangle order.
            n = mul(unit(cross(sub(b, a), sub(c, a))), -1)
            faces.append(tuple((p, n, ((p[0] + 105) / 210, (p[1] + 105) / 210),
                                (horn, max(side, 0), max(-side, 0), 1)) for p in (a, b, c)))
    return faces


def remount(face, side):
    values = []
    for p, n, uv, color in face:
        x, y, z = sub(p, (85, side * 57, 55))
        values.append(((12 + x * .82, side * 17 - y * .82, 131 - z * .82),
                       (n[0], -n[1], -n[2]), uv, color))
    return tuple(values)


def pack(*sections):
    vertices, triangles, slots = {}, [], []
    for s, faces in enumerate(sections):
        for face in faces:
            a, b, c = (v[0] for v in face)
            area = cross(sub(b, a), sub(c, a))
            if dot(area, area) <= 1e-12:
                continue
            if sum(dot(area, v[1]) for v in face) >= 0:
                n = mul(unit(area), -1)
                face = tuple((p, n, uv, color) for p, _, uv, color in face)
            triangles.append([vertices.setdefault(v, len(vertices)) for v in face])
            slots.append(s)
    p, n, uv, c = map(list, zip(*vertices))
    return dict(p=p, n=n, uv=uv, c=c, t=triangles, s=slots)


def cut_level(model, level, index):
    head = select(model, level, "head", ("Flesh", "Glass"))
    assert len(head) == HEAD_COUNTS[index], (index, len(head))
    flesh = model["slots"].index("Flesh")
    groups = sorted(islands(level, [q for q in head if q[1] == flesh]), key=len, reverse=True)
    # Levels 2 and 3 build the ribs as separate bars on the glass envelope.
    kept = [group for group in groups if max(level["p"][v][2] for face, _ in group for v in face) > 134]
    cage = clip([tuple(vertex(level, v) for v in face) for face, _ in kept[0]], PIVOT[2], True)
    cage_cap = cap(cage, PIVOT[2])
    ribs = [tuple(vertex(level, v) for v in face) for group in kept[1:] for face, _ in group]
    glass = [tuple(vertex(level, v) for v in face) for face, slot in head if slot != flesh]
    assert cage and cage_cap and glass, (index, len(cage), len(cage_cap), len(glass))
    skin = cage + cage_cap + ribs
    claws = []
    for side, bone in ((-1, "leg_01_b"), (1, "leg_02_b")):
        raw = select(model, level, bone, ("Bone",))
        assert len(list(islands(level, raw))) == 1
        cut = clip([tuple(vertex(level, v, 1, side) for v in face) for face, _ in raw], 55, False)
        caps = cap(cut, 55, 1, side)
        assert cut and caps
        skin.extend(remount(face, side) for face in cut + caps)
        claws.append(dict(raw=len(raw), cut=len(cut), cap=len(caps)))
    return pack(skin, glass), dict(raw_head=len(head), omitted_head_islands=len(groups) - len(kept),
                                   cage=len(cage), cage_cap=len(cage_cap), ribs=len(ribs), glass=len(glass), claws=claws)


def validate(level, sections=(0, 1)):
    p, n, uv, c = (level[k] for k in ("p", "n", "uv", "c"))
    assert len(p) == len(n) == len(uv) == len(c)
    assert all(isfinite(q) for row in p + n + uv + c for q in row)
    assert all(-.02 <= q <= 1.02 for row in uv for q in row)
    assert set(level["s"]) == set(sections) and len(level["s"]) == len(level["t"])
    for t in level["t"]:
        assert len(set(t)) == 3 and all(0 <= v < len(p) for v in t)
        a, b, c = (p[v] for v in t)
        area = cross(sub(b, a), sub(c, a))
        assert dot(area, area) > 1e-12
        assert sum(dot(area, n[v]) for v in t) < 1e-4, (t, [p[v] for v in t])


def mean(points):
    return tuple(sum(axis) / len(points) for axis in zip(*points))


def contour(faces, height, count):
    """Intersect the actual donor collar at height and sample the outer rim."""
    segments = []
    for face in faces:
        edges = [(a, b) for a, b in zip(face, face[1:] + face[:1]) if (a[2] > height) != (b[2] > height)]
        if edges:
            a, b = [add(a, mul(sub(b, a), (height - a[2]) / (b[2] - a[2]))) for a, b in edges]
            segments.append((a, b))
    ring = []
    for i in range(count):
        angle = 2 * pi * i / count
        axis = (cos(angle), sin(angle), 0)
        side = (-axis[1], axis[0], 0)
        distances = []
        for a, b in segments:
            start, end = dot(a, side), dot(b, side)
            if (start > 0) != (end > 0):
                distances.append(dot(add(a, mul(sub(b, a), start / (start - end))), axis))
        radius = max(distances)
        assert radius > 0, (height, angle)
        ring.append((axis[0] * radius, axis[1] * radius, height))
    return ring


def face_vertices(triangle):
    a, b, c = triangle
    n = mul(unit(cross(sub(b, a), sub(c, a))), -1)
    return tuple((p, n, ((p[0] + 105) / 210, (p[1] + 105) / 210), (0, 0, 0, 1)) for p in triangle)


def far_collar(source, triangles):
    positions = [tuple(tuple(source["p"][v]) for v in tri) for tri, _ in triangles]
    count = 12
    lower, upper = [contour(positions, z, count) for z in (PIVOT[2] + .02, 135)]
    lower = [p[:2] + (PIVOT[2],) for p in lower]
    faces = []
    for i in range(count):
        j = (i + 1) % count
        faces.extend(((lower[i], upper[i], upper[j]), (lower[i], upper[j], lower[j])))
    for i in range(1, count - 1):
        faces.extend(((lower[0], lower[i], lower[i+1]), (upper[0], upper[i+1], upper[i])))
    return list(map(face_vertices, faces))


def outer_ribs(source, groups, centre):
    """Source LOD3 exports 30 triangular prisms, each as three successive quad pairs."""
    ribs = []
    order = {tuple(tri): i for i, tri in enumerate(source["t"])}
    for group in groups:
        sorted_faces = sorted((t for t, _ in group), key=lambda t: order[tuple(t)])
        assert len(sorted_faces) % 6 == 0
        for i in range(0, len(sorted_faces), 6):
            bar = sorted_faces[i:i+6]
            assert len({key(source["p"][v]) for t in bar for v in t}) == 6
            pairs = [bar[j:j+2] for j in (0, 2, 4)]
            assert all(len({key(source["p"][v]) for t in pair for v in t}) == 4 for pair in pairs)
            def outward(pair):
                a, b, c = (tuple(source["p"][v]) for v in pair[0])
                midpoint = mean([source["p"][v] for t in pair for v in t])
                return dot(mul(unit(cross(sub(b, a), sub(c, a))), -1), sub(midpoint, centre))
            ribs.extend(tuple(vertex(source, v) for v in t) for t in max(pairs, key=outward))
    assert len(ribs) == 60
    return ribs


def faces_by_slot(level, slot):
    return [tuple(tuple(level[k][v] for k in ("p", "n", "uv", "c")) for v in tri)
            for tri, s in zip(level["t"], level["s"]) if s == slot]


def reduce_far(model, source, cut):
    groups = sorted(islands(source, select(model, source, "head", ("Flesh",))), key=len, reverse=True)
    collar = far_collar(source, groups[0])
    ribs = outer_ribs(source, groups[1:], model["head"]["centre_cm"])
    claws = [face for face in faces_by_slot(cut, 0) if face[0][3][0]]
    result = pack(collar + ribs + claws, faces_by_slot(cut, 1))
    validate(result)
    return result, dict(collar=len(collar), ribs=len(ribs), claws=len(claws), glass=20)


def pane_key(face):
    return tuple(sorted(key(v[0]) for v in face))


def pane_uvs(index):
    x, y = (index % 5) * PANE_TILE, (index // 5) * PANE_TILE
    near, far = PANE_MARGIN + .5, PANE_TILE - PANE_MARGIN - .5
    return [((x+u)/ATLAS_SIZE, (y+v)/ATLAS_SIZE) for u, v in ((near, near), (far, near), (near, far))]


def bake_level(level, pane_indices):
    opaque = []
    for face in faces_by_slot(level, 0):
        opaque.append(tuple((p, n, uv, (.46, .35, .23, 0) if c[0] else (.105, .040, .126, 0))
                            for p, n, uv, c in face))
    panes = []
    for face in faces_by_slot(level, 1):
        # Match corners by rest position so LODs may order the same surface differently.
        pair = dict(zip(pane_key(face), pane_uvs(pane_indices[pane_key(face)])))
        panes.append(tuple((p, n, pair[key(p)], (.074, .059, .095, 1)) for p, n, _, _ in face))
    baked = pack(opaque + panes)
    baked["s"] = [2] * len(baked["s"])
    return baked


def wire_distance(point, half_height, pitch):
    """Distance to the specimen glass master's 60-degree, five-turn interior thread."""
    x, y, z = point
    turn = atan2(y, x) / (2 * pi)
    last = int(half_height / pitch)
    winding_z = (max(-last, min(last, round(z / pitch - turn))) + turn) * pitch
    radius = .56 * sqrt(max(0, 1 - (winding_z / (half_height * 1.03)) ** 2))
    return sqrt((sqrt(x*x + y*y) - radius) ** 2 + (z - winding_z) ** 2)


def pane_red(point, normal, rest):
    # Bake the internal red through the pane along its inward normal in the donor frame.
    # These are the current specimen master defaults in glass_shaders.py:54-55,110-112.
    radius, _, height = rest["radii_cm"]
    lean = radians(60)
    real, imag = cos(lean), sin(lean)
    half_height = .60 * ((height / radius) * real * real + imag * imag)
    pitch = 2 * half_height / 5
    x, y, z = mul(sub(point, rest["centre_cm"]), 1 / radius)
    nx, ny, nz = normal
    start = (real*x - imag*z, y, imag*x + real*z)
    step = mul((real*nx - imag*nz, ny, imag*nx + real*nz), -.035)
    red = 0.
    for i in range(60):
        d = wire_distance(add(start, mul(step, i)), half_height, pitch)
        red = max(red, max(0, min(1, (.117 - d) / .064)) * exp(-.58 * i * .035))
    return round(255 * red)


def bake_atlas(panels, rest):
    pixels = bytearray(ATLAS_SIZE**2)
    for index, face in enumerate(panels):
        a, b, c = face
        normal = unit(face[0][1])
        for y in range(PANE_TILE):
            for x in range(PANE_TILE):
                u, v = [max(0., (k - PANE_MARGIN) / (PANE_TILE - 2*PANE_MARGIN - 1)) for k in (x, y)]
                total = max(1., u + v)
                point = add(a[0], add(mul(sub(b[0], a[0]), u/total), mul(sub(c[0], a[0]), v/total)))
                row = (index//5) * PANE_TILE + y
                col = (index%5) * PANE_TILE + x
                pixels[row*ATLAS_SIZE + col] = pane_red(point, normal, rest)
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    # RGB with the same linear mask in each channel. The importer sets TC_Masks.
    rows = bytearray()
    for offset in range(0, len(pixels), ATLAS_SIZE):
        rows.append(0)
        rows.extend(v for gray in pixels[offset:offset+ATLAS_SIZE] for v in (gray, gray, gray))
    header = struct.pack(">2I5B", ATLAS_SIZE, ATLAS_SIZE, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")
    assert max(pixels) > 176 and min(pixels) == 0
    return png, sum(q > 16 for q in pixels)


def nearest(seed, a, b, c, normal):
    point = sub(seed, mul(normal, dot(sub(seed, a), normal)))
    pairs = ((a, b), (b, c), (c, a))
    if all(dot(cross(sub(q, p), sub(point, p)), normal) <= 0 for p, q in pairs):
        return point
    edges = [sub(q, p) for p, q in pairs]
    points = [add(p, mul(e, max(0, min(1, dot(sub(seed, p), e) / dot(e, e)))))
              for (p, _), e in zip(pairs, edges)]
    return min(points, key=lambda x: dot(sub(x, seed), sub(x, seed)))


def claw_clearance(level):
    p, mask = level["p"], level["c"]
    cage = [t for t, slot in zip(level["t"], level["s"]) if slot == 0 and not mask[t[0]][0]]
    result = []
    for channel in (2, 1):
        bases = {key(v) for v, c in zip(p, mask) if c[channel] and abs(v[2] - 131) < 1e-4}
        assert bases
        centre = tuple(sum(axis) / len(bases) for axis in zip(*bases))
        distances = []
        for t in cage:
            a, b, c = (p[v] for v in t)
            n = mul(unit(cross(sub(b, a), sub(c, a))), -1)
            offset = sub(nearest(centre, a, b, c, n), centre)
            distances.append(dot(offset, offset))
        gap = sqrt(min(distances))
        assert gap < 2, (channel, centre, gap)
        result.append(round(gap, 3))
    return result


def mounted_bounds(level, seat, axes, scale, growth):
    forward, right, up = axes
    angle = radians(-26 * (1 - growth))
    points = []
    for x, y, z in level["p"]:
        a = x * (.35 + .65 * growth)
        b = y * (.42 + .58 * growth)
        c = (z - PIVOT[2]) * growth
        x, z = a * cos(angle) + c * sin(angle), c * cos(angle) - a * sin(angle)
        points.append(add(seat, mul(add(add(mul(forward, x), mul(right, b)), mul(up, z)), scale)))
    return bounds(points)


def fit(name, seed, levels):
    host, digest = record(name)
    rest = next(b["at"] for b in host["bones"] if b["name"] == "body")
    own = host["lods"][0]
    envelope = bounds(own["p"])
    ranked = []
    for t, _ in select(host, own, "body", ("Flesh",)):
        a, b, c = (own["p"][v] for v in t)
        area = cross(sub(b, a), sub(c, a))
        if dot(area, area) < 1e-12:
            continue
        normal = mul(unit(area), -1)
        if normal[1] >= -.22 or normal[2] < -.25:
            continue
        point = nearest(seed, a, b, c, normal)
        ranked.append((dot(sub(point, seed), sub(point, seed)), point, normal))
    _, point, normal = min(ranked)
    seat = sub(point, mul(normal, 3))
    size = min(110, max(55, .28 * (envelope[1][1] - envelope[0][1])))
    scale = size / (max(p[2] for p in levels[1]["p"]) - PIVOT[2])
    up = unit(add((.38 if name == "Ram" else -.12, 0, .78), mul(normal, .75)))
    right = unit(cross(up, (1, 0, 0)))
    forward = cross(right, up)
    native_glass = (min(own["p"][v][2] for t, _ in select(host, own, "head", ("Glass",)) for v in t)
                    if name == "QuillWalker" else None)
    sample_bounds = {}
    for growth in (.12, .25, .50, .75, 1.0):
        boxes = [mounted_bounds(q, seat, (forward, right, up), scale, growth) for q in levels]
        lo, hi = bounds([x for box in boxes for x in box])
        for axis in (0, 1):
            margin = (envelope[1][axis] - envelope[0][axis]) * .15
            assert envelope[0][axis] - margin <= lo[axis] <= hi[axis] <= envelope[1][axis] + margin
        assert lo[2] > 0 and (native_glass is None or hi[2] < native_glass)
        sample_bounds[str(growth)] = [lo, hi]
    return dict(source_sha256=digest, seed_cm=seed, body_rest_cm=rest, surface_cm=key(point),
                surface_normal=key(normal), relative_seat_cm=key(sub(seat, rest)), forward=key(forward),
                up=key(up), scale=round(scale, 6), host_bounds_cm=envelope, graft_bounds_at_growth_cm=sample_bounds,
                native_glass_min_z_cm=native_glass)


def camera_report(close, hosts):
    # UE computes diameter as max(P00, P11) times the bounds radius over slant distance.
    # 90-degree vertical FOV uses a multiplier of 1 in the 16:9 MaintainYFOV projection.
    centre = mean(bounds(close["p"]))
    radius = max(dist(centre, p) for p in close["p"])
    sizes = {name: [round(radius * host["scale"] / cm, 6) for cm in (3000, 5000)]
             for name, host in hosts.items()}
    assert all(SCREEN_SIZES[2] < near <= SCREEN_SIZES[1] and far <= SCREEN_SIZES[2]
               for near, far in sizes.values()), sizes
    return dict(reference_fov_degrees=90, aspect_ratio="16:9, MaintainYFOV", pitch_degrees=56,
                sample_distance_cm=(3000, 5000), close_rest_sphere_cm=round(radius, 5),
                projected_diameters=sizes, maximum_detail_distance_cm=(3000, 5000))


def build(atlas_path=None):
    model, digest = record("Crawler")
    levels, report = [], []
    for i, source in enumerate(model["lods"]):
        level, stats = cut_level(model, source, i)
        validate(level)
        levels.append(level)
        report.append(dict(source_lod=i, **stats, vertices=len(level["p"]), triangles=len(level["t"]),
                           bounds_cm=bounds(level["p"]), claw_base_to_cage_cm=claw_clearance(level)))
    far, far_parts = reduce_far(model, model["lods"][3], levels[3])
    far_parts["claw_base_to_cage_cm"] = claw_clearance(far)
    panes = sorted(faces_by_slot(levels[2], 1), key=pane_key)
    pane_indices = {pane_key(face): i for i, face in enumerate(panes)}
    assert len(pane_indices) == 20
    assert set(pane_indices) == {pane_key(face) for face in faces_by_slot(far, 1)}
    # Use the same sorted corner order for the pane pixels and the UV winding on both LODs.
    atlas, red_pixels = bake_atlas([sorted(face, key=lambda v: key(v[0])) for face in panes], model["head"])
    if atlas_path is not None:
        atlas_path.write_bytes(atlas)
    imported = [levels[1], bake_level(levels[2], pane_indices), bake_level(far, pane_indices)]
    import_report = []
    for lod, (geometry, slots, budget) in enumerate(zip(imported, LOD_SLOTS, LOD_BUDGETS)):
        validate(geometry, slots)
        assert len(geometry["t"]) <= budget, (lod, len(geometry["t"]), budget)
        import_report.append(dict(lod=lod, triangles=len(geometry["t"]), budget=budget, sections=len(slots),
                                  material_slots=slots, bounds_cm=bounds(geometry["p"])))
    hosts = {name: fit(name, seed, [*levels, far]) for name, seed in HOSTS.items()}
    manifest = dict(source="Crawler.json", sha256=digest, pivot_cm=PIVOT, glass_rest=model["head"],
                    selectors={"cage": "head:Flesh, collar Z >= 124; keep low-LOD bars touching the glass, drop whisker islands with max Z <= 134",
                               "glass": "head:Glass, original positions",
                               "talons": "leg_01_b and leg_02_b:Bone, Z <= 55, remounted"},
                    sections=["SkinAndClaw", "SpecimenGlass", "BakedGraft"], lods=report,
                    import_source_lods=IMPORT_LEVELS, import_lods=import_report, far_parts=far_parts,
                    atlas=dict(size=ATLAS_SIZE, panes=len(panes), sha256=sha256(atlas).hexdigest(),
                               png_bytes=len(atlas), red_mask_pixels=red_pixels),
                    screen_sizes=SCREEN_SIZES, camera=camera_report(levels[1], hosts), hosts=hosts)
    return manifest, imported


if __name__ == "__main__":
    report, levels = build()
    if "--write-geometry" in sys.argv:
        (WORK / "graft_geometry.json").write_text(json.dumps(levels, separators=(",", ":")), encoding="utf-8")
    print(json.dumps(report, indent=2))
