"""Computes the Radixite Repair Cell placement per hull mesh (repair_cell_placements.json) from the runtime mesh dump
(Saved/FieldKits/RepairCell/hosts.json, parse_repair_cell_dump.py), the mesh probe (probe.json: hull triangles, turret
vertices) and the turret bone probe (turret_bones.json: gun bones, trunnions, vertex weights).

Every placement is a transform relative to the hull mesh component. One (x, y, yaw) per vehicle family (so every
variant carries the cell in the same place) with the seat height per hull mesh. A spot is valid when:
  - deck: the hull's top surface under the footprint is present, tilted onto a plane fitted to it (gaps under the plate within MAX_DECK_GAP_CM), at engine-deck height
    (near the turret ring height, which keeps the cell off track guards), and no hull vertex rises into the cell
    (antennas, poles, hatches, stowage);
  - keep-outs: MG 42 kit gunner deck spot on the Pz 38(t) R hulls, hull MGs, flags;
  - turret: nothing that turns with the turret enters the cell when swept through 360 degrees of yaw. Gun / rack
    vertices (by their dominant bone) are pitched about their bone's trunnion through the Blueprint pitch range
    (InitChildTurret pins: tank guns -15..20, laser -8..15, rocket racks -20..55, AA full range assumed). The sweep is a
    lowest-height-per-radius profile, compared only over the footprint's own radius range.
Guns may not clear the cell at full depression (a long barrel overhangs the whole rear deck): then the spot must clear
the gun at 0 degrees and the solver maximises the depression at which the gun first touches the cell, and reports it
next to the depression at which the gun already touches the bare hull there.

    python solve_repair_cell_placements.py
Writes Saved/FieldKits/RepairCell/solved_placements.json, solve_report.txt and topdown/<hull>.png.
"""
import json
import math
from pathlib import Path

from PIL import Image, ImageDraw

OUT = Path("D:/UE5Projects/RTS_Survival/Saved/FieldKits/RepairCell")
TOOLS = Path(__file__).resolve().parent
HOSTS = json.load(open(OUT / "hosts.json"))["hosts"]
MESHES = json.load(open(OUT / "probe.json"))["hulls"]
BONES = json.load(open(OUT / "turret_bones.json")) if (OUT / "turret_bones.json").exists() else {}

# Cell mesh bounds in cm (model_radix_repair_cell.py), origin at the plate bottom centre; terminal box at +X.
CELL_MIN = (-25.9, -13.3, 0.0)
CELL_MAX = (26.7, 13.3, 25.4)
CLEARANCE_CM = 5.0
SAMPLES_X = 9
SAMPLES_Y = 5
MAX_DECK_TILT_DEG = 20.0
MAX_DECK_GAP_CM = 6.0
MEAN_DECK_GAP_CM = 3.5
# The deck must go on around the cell: a ring PERCH_RING_CM outside the footprint may drop more than PERCH_DROP_CM
# below the plate on at most this fraction of its samples (a cell may stand next to a box, not on top of one).
PERCH_RING_CM = 10.0
PERCH_RING_SAMPLES = 32
PERCH_DROP_CM = 12.0
PERCH_MAX_DROPPED_FRACTION = 0.25
RISE_ABOVE_SEAT_CM = 2.0
RISE_CHECK_EXTRA_CM = 30.0
# Engine deck band relative to the turret pivot height (tank space).
DECK_BAND_BELOW_PIVOT_CM = 25.0
DECK_BAND_ABOVE_PIVOT_CM = 10.0
RADIUS_BIN_CM = 2.0
PITCH_STEP_DEG = 2.5
GUN = (-15.0, 20.0)
LASER = (-8.0, 15.0)
RACK = (-20.0, 55.0)
AA = (-10.0, 85.0)
# Pitch range per turret mesh asset name; meshes not listed do not pitch.
PITCHED_MESHES = {
    "SK_PZII_2cm_WeaponSystem": GUN, "SK_PZIIF_Radixite_WeaponSystem": GUN,
    "SK_Puma_Turret": GUN, "SK_Puma_DualBarrel_Turret": GUN, "SK_Puma_OverchargedBeam_Turret": GUN,
    "SK_Puma_RadixiteSniper_Turret": GUN, "SK_FlamePuma_Turret": GUN,
    "SK_Panzerjager_Laser": LASER,
    "SK_PanzerIII_Turret": GUN, "SK_PanzerIIIJ_Radixite_Turret": GUN, "SK_PanzerIIIJ_Rocket_Turret": GUN,
    "PZIII_AA": AA, "SK_PzIIIAA_Drilling_Turret": AA, "SK_PzIIIAA_Flak41_Turret": AA,
    "SK_Pzwerfer_RocketLauncher": RACK, "SK_Pz38tRockets_IncendiarySalvo_Launcher": RACK,
    "SK_Pz38tRockets_PrecisionMissile_Launcher": RACK,
}
# Rockets riding the rack pitch with it (static meshes attached to the turret).
RACK_RIDERS = ("SM_Pz38tRockets_IncendiaryRocket", "SM_Pz38tRockets_PrecisionMissile", "SM_PanzerIIIJ_Rocket")
# Bone-name tokens of bones that pitch (turret_bones.json: B_Mantlet / B_Elv / B_Mount carry B_Gun*, B_Mg, B_Rockets,
# B_Clip, B_Mag*, B_Drum, B_Shroud). Root bones never pitch, even when their name matches ("PzIIIAAFlak41Gun").
PITCH_BONE_TOKENS = ("mantlet", "elv", "mount", "gun", "mg", "rocket", "clip", "mag", "drum", "shroud")
FAMILIES = {
    # world-size scale of the cell; deck search starts this far behind the turret pivot
    "PzII_F": {"scale": 0.85},
    "Puma": {"scale": 0.9},
    "PzJager_Laser": {"scale": 0.85},
    "PzIII_J": {"scale": 1.0},
    "PzIII_AA": {"scale": 1.0},
    "Pz38t_R": {"scale": 0.85},
}
ELIGIBLE = {
    "PzII_F": "PzII_F", "PzII_F_RadixiteAutocannon": "PzII_F", "PzII_F_SpacedArmor": "PzII_F",
    "PzII_F_Strike": "PzII_F",
    "Puma": "Puma", "Puma_DualBarrel": "Puma", "Puma_OverchargedBeam": "Puma", "Puma_RadixiteSniper": "Puma",
    "FlamePuma": "Puma",
    "PzJager_Laser": "PzJager_Laser",
    "PzIII_J": "PzIII_J", "PzIII_J_Commander": "PzIII_J", "PzIII_J_RadixiteCannon": "PzIII_J",
    "PzIII_J_RocketLauncher": "PzIII_J",
    "PzIII_AA": "PzIII_AA", "PzIII_AA_Drilling": "PzIII_AA", "PzIII_AA_Flak41": "PzIII_AA",
    "Pz38t_R": "Pz38t_R", "Pz38t_R_IncendiarySalvo": "Pz38t_R", "Pz38t_R_PrecisionMissile": "Pz38t_R",
}
# Hull-local keep-outs: (x, y, radius) in cm on the named hull meshes.
KEEP_OUTS = {
    # MG 42 kit gunner (KitGunner_38t socket) and his gun's swing.
    # The MG 42 kit gunner stands on the deck; his MG swings at chest height, far above the cell, so only his body.
    "SM_Hull_PZ38_T": [(-112.0, -11.0, 42.0)],
    "SM_Hull_Pz38tRockets_IncendiarySalvo": [(-112.0, -11.0, 42.0)],
}
YAWS = (0.0, 90.0, 180.0, 270.0)
FLAG_POLE_KEEP_OUT_CM = 30.0
SHRINK_FACTORS = (0.85, 0.7)
GRID_STEP_CM = 3.0
TOPDOWN_CM_PER_PIXEL = 2.0


def rotation_matrix(pitch, yaw, roll):
    """FRotationMatrix axes (X, Y, Z) for an Unreal rotator in degrees."""
    sp, cp = math.sin(math.radians(pitch)), math.cos(math.radians(pitch))
    sy, cy = math.sin(math.radians(yaw)), math.cos(math.radians(yaw))
    sr, cr = math.sin(math.radians(roll)), math.cos(math.radians(roll))
    return ((cp * cy, cp * sy, sp),
            (sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp),
            (-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp))


def transform_point(component, point):
    axes = rotation_matrix(*component["rot_pyr"])
    scaled = [point[i] * component["scale"][i] for i in range(3)]
    return [component["loc"][i] + scaled[0] * axes[0][i] + scaled[1] * axes[1][i] + scaled[2] * axes[2][i]
            for i in range(3)]


def asset_path(component):
    return component["asset"].split(".")[0]


def asset_name(component):
    return asset_path(component).split("/")[-1]


def bounds_points(component):
    center, extent = component["bounds_center"], component["bounds_extent"]
    return [[center[0] + sx * extent[0], center[1] + sy * extent[1], center[2] + sz * extent[2]]
            for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)]


def split_host(meshes):
    visible = [mesh for mesh in meshes if mesh["visible"]]
    vehicle_actor = next(mesh["actor"] for mesh in visible if mesh["component"] == "TrackMesh")
    hull = next(mesh for mesh in visible if mesh["actor"] == vehicle_actor and mesh["component"] == "Hull")
    turret_names = {"Turret", "TurretCollision"}
    turret = [mesh for mesh in visible if mesh["actor"] != vehicle_actor or mesh["parent"] in turret_names]
    pivot_component = next(mesh for mesh in visible if mesh["actor"] != vehicle_actor and mesh["component"] == "Turret")
    fixed = [mesh for mesh in visible if mesh["actor"] == vehicle_actor and mesh not in turret
             and mesh["component"] not in ("TrackMesh", "Hull")]
    return hull, turret, pivot_component, fixed


def pitch_parts(component):
    """[(trunnion tank point, pitch range, [tank points])] for the pitching parts, and the non-pitching tank points."""
    name = asset_name(component)
    mesh = MESHES.get(asset_path(component), {})
    vertices = mesh.get("vertices") or []
    # Instanced components (rocket racks) carry their scale on the instances: only their bounds are reliable.
    if "Instance" in component["component"] or not vertices:
        return [], bounds_points(component)
    points = [transform_point(component, vertex) for vertex in vertices]
    pitch_range = PITCHED_MESHES.get(name)
    if pitch_range is None:
        return [], points
    bones = BONES.get(asset_path(component), {})
    if "bones" not in bones or len(bones["vertex_bone"]) != len(vertices):
        # No bone data: every vertex ahead of the turret axis pitches about the turret pivot at barrel height.
        trunnion = transform_point(component, [0.0, 0.0, max(v[2] for v in vertices) * 0.6])
        forward = [p for p, v in zip(points, vertices) if v[0] > 0.0]
        rest = [p for p, v in zip(points, vertices) if v[0] <= 0.0]
        return [(trunnion, pitch_range, forward)], rest
    pitch_bones = pitching_bones(bones["bones"])
    by_bone = {}
    rest = []
    for point, bone in zip(points, bones["vertex_bone"]):
        root = pitch_bones.get(bone)
        if root is None:
            rest.append(point)
            continue
        by_bone.setdefault(root, []).append(point)
    parts = []
    bone_by_index = {bone["index"]: bone for bone in bones["bones"]}
    for root, group in by_bone.items():
        parts.append((transform_point(component, bone_by_index[root]["loc"]), pitch_range, group))
    return parts, rest


def pitching_bones(bones):
    """Maps every bone that pitches to its top-most pitching ancestor (whose location is the trunnion)."""
    by_index = {bone["index"]: bone for bone in bones}

    def pitches(bone):
        return bone["parent"] >= 0 and any(token in bone["name"].lower() for token in PITCH_BONE_TOKENS)

    result = {}
    for bone in bones:
        root = None
        current = bone
        while current is not None:
            if pitches(current):
                root = current["index"]
            current = by_index.get(current["parent"])
        if root is not None:
            result[bone["index"]] = root
    return result


class Sweep:
    """Lowest tank-space z reached per radius bin (about the turret axis), per pitch angle and overall."""

    def __init__(self, pivot):
        self.pivot = pivot
        self.static = {}
        self.pitched = {}

    @staticmethod
    def add(profile, radius, z):
        index = int(radius / RADIUS_BIN_CM)
        if z < profile.get(index, float("inf")):
            profile[index] = z

    def add_static(self, point):
        self.add(self.static, math.hypot(point[0] - self.pivot[0], point[1] - self.pivot[1]), point[2])

    def add_pitched(self, trunnion, pitch_range, points):
        """Pitch about the trunnion's Y axis (turret frame = tank frame, turrets dumped at yaw 0)."""
        steps = int(round((pitch_range[1] - pitch_range[0]) / PITCH_STEP_DEG))
        for step in range(steps + 1):
            pitch = pitch_range[0] + step * PITCH_STEP_DEG
            profile = self.pitched.setdefault(round(pitch, 2), {})
            s, c = math.sin(math.radians(pitch)), math.cos(math.radians(pitch))
            ring = {}
            for point in points:
                a, b, h = point[0] - trunnion[0], point[1] - trunnion[1], point[2] - trunnion[2]
                x = trunnion[0] + a * c - h * s
                z = trunnion[2] + a * s + h * c
                radius = math.hypot(x - self.pivot[0], trunnion[1] + b - self.pivot[1])
                self.add(ring, radius, z)
            fill_gaps(ring)
            for index, z in ring.items():
                if z < profile.get(index, float("inf")):
                    profile[index] = z

    def lowest(self, radius_min, radius_max, max_pitch_depression=None):
        """Lowest z any turret part reaches over [radius_min, radius_max] (pitch limited to >= the given angle)."""
        first, last = int(max(radius_min, 0.0) / RADIUS_BIN_CM), int(radius_max / RADIUS_BIN_CM)
        # The turret body is solid: its floor spans every radius inside its outline, but a low-poly mesh only has
        # vertices at the rim. So a non-pitching part shadows every radius inside it.
        low = min((z for index, z in self.static.items() if index >= first), default=float("inf"))
        for index in range(first, last + 1):
            for pitch, profile in self.pitched.items():
                if max_pitch_depression is not None and pitch < max_pitch_depression:
                    continue
                low = min(low, profile.get(index, float("inf")))
        return low

    def contact_pitch(self, radius_min, radius_max, top):
        """Most raised pitch at which a pitching part gets down to the top height (None: never)."""
        first, last = int(max(radius_min, 0.0) / RADIUS_BIN_CM), int(radius_max / RADIUS_BIN_CM)
        touching = [pitch for pitch, profile in self.pitched.items()
                    if any(profile.get(index, float("inf")) <= top for index in range(first, last + 1))]
        return max(touching) if touching else None


def fill_gaps(profile):
    """Barrel vertices sit only at ring ends: interpolate the lowest z across empty bins between occupied ones."""
    if not profile:
        return
    indices = sorted(profile)
    for left, right in zip(indices, indices[1:]):
        for index in range(left + 1, right):
            t = (index - left) / (right - left)
            profile[index] = profile[left] * (1.0 - t) + profile[right] * t


def build_deck(hull):
    """Hull triangles and vertices in hull-local space bucketed on a 20 cm XY grid."""
    mesh = MESHES[asset_path(hull)]
    vertices = mesh["vertices"]
    buckets = {}
    for triangle in mesh["triangles"]:
        points = [vertices[index] for index in triangle]
        for bx in range(int(math.floor(min(p[0] for p in points) / 20)), int(math.floor(max(p[0] for p in points) / 20)) + 1):
            for by in range(int(math.floor(min(p[1] for p in points) / 20)),
                            int(math.floor(max(p[1] for p in points) / 20)) + 1):
                buckets.setdefault((bx, by), []).append(points)
    vertex_buckets = {}
    for vertex in vertices:
        vertex_buckets.setdefault((int(math.floor(vertex[0] / 20)), int(math.floor(vertex[1] / 20))), []).append(vertex)
    return buckets, vertex_buckets


def top_surface(buckets, x, y):
    """Highest hull surface at (x, y), or None."""
    best = None
    for a, b, c in buckets.get((int(math.floor(x / 20)), int(math.floor(y / 20))), []):
        det = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(det) < 1e-6:
            continue
        l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / det
        l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / det
        l3 = 1.0 - l1 - l2
        if min(l1, l2, l3) < -1e-4:
            continue
        z = l1 * a[2] + l2 * b[2] + l3 * c[2]
        best = z if best is None else max(best, z)
    return best


def footprint_local(cx, cy, yaw, lx, ly):
    s, c = math.sin(math.radians(yaw)), math.cos(math.radians(yaw))
    return cx + lx * c - ly * s, cy + lx * s + ly * c


def footprint_corners(cx, cy, yaw, scale):
    return [footprint_local(cx, cy, yaw, CELL_MIN[0] * scale, CELL_MIN[1] * scale),
            footprint_local(cx, cy, yaw, CELL_MAX[0] * scale, CELL_MIN[1] * scale),
            footprint_local(cx, cy, yaw, CELL_MAX[0] * scale, CELL_MAX[1] * scale),
            footprint_local(cx, cy, yaw, CELL_MIN[0] * scale, CELL_MAX[1] * scale)]


def footprint_samples(cx, cy, yaw, scale):
    for i in range(SAMPLES_X):
        lx = (CELL_MIN[0] + (CELL_MAX[0] - CELL_MIN[0]) * i / (SAMPLES_X - 1)) * scale
        for j in range(SAMPLES_Y):
            ly = (CELL_MIN[1] + (CELL_MAX[1] - CELL_MIN[1]) * j / (SAMPLES_Y - 1)) * scale
            yield footprint_local(cx, cy, yaw, lx, ly)


def to_footprint(px, py, cx, cy, yaw):
    s, c = math.sin(math.radians(yaw)), math.cos(math.radians(yaw))
    return (px - cx) * c + (py - cy) * s, -(px - cx) * s + (py - cy) * c


def distance_to_footprint(px, py, cx, cy, yaw, scale):
    """Smallest XY distance from a hull-local point to the footprint (0 inside)."""
    lx, ly = to_footprint(px, py, cx, cy, yaw)
    dx = max(CELL_MIN[0] * scale - lx, 0.0, lx - CELL_MAX[0] * scale)
    dy = max(CELL_MIN[1] * scale - ly, 0.0, ly - CELL_MAX[1] * scale)
    return math.hypot(dx, dy)


def farthest_on_footprint(px, py, cx, cy, yaw, scale):
    return max(math.hypot(x - px, y - py) for x, y in footprint_corners(cx, cy, yaw, scale))


def fit_plane(points):
    """Least-squares z = a + b x + c y."""
    n = len(points)
    sx = sum(p[0] for p in points); sy = sum(p[1] for p in points); sz = sum(p[2] for p in points)
    sxx = sum(p[0] * p[0] for p in points); syy = sum(p[1] * p[1] for p in points)
    sxy = sum(p[0] * p[1] for p in points); sxz = sum(p[0] * p[2] for p in points)
    syz = sum(p[1] * p[2] for p in points)
    matrix = [[n, sx, sy], [sx, sxx, sxy], [sy, sxy, syy]]
    vector = [sz, sxz, syz]

    def det3(m):
        return (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]))

    determinant = det3(matrix)
    if abs(determinant) < 1e-9:
        return None
    result = []
    for column in range(3):
        replaced = [row[:] for row in matrix]
        for row in range(3):
            replaced[row][column] = vector[row]
        result.append(det3(replaced) / determinant)
    return result


def seat_rotator(yaw, b, c):
    """Unreal rotator that turns the cell to the footprint yaw and tilts it onto the plane z = a + b x + c y."""
    forward = (math.cos(math.radians(yaw)), math.sin(math.radians(yaw)))
    x_axis = (forward[0], forward[1], b * forward[0] + c * forward[1])
    length = math.sqrt(sum(v * v for v in x_axis))
    x_axis = tuple(v / length for v in x_axis)
    normal_length = math.sqrt(b * b + c * c + 1.0)
    z_axis = (-b / normal_length, -c / normal_length, 1.0 / normal_length)
    y_axis = (z_axis[1] * x_axis[2] - z_axis[2] * x_axis[1], z_axis[2] * x_axis[0] - z_axis[0] * x_axis[2],
              z_axis[0] * x_axis[1] - z_axis[1] * x_axis[0])
    pitch = math.degrees(math.atan2(x_axis[2], math.hypot(x_axis[0], x_axis[1])))
    yaw_out = math.degrees(math.atan2(x_axis[1], x_axis[0]))
    plain_y = rotation_matrix(pitch, yaw_out, 0.0)[1]
    roll = math.degrees(math.atan2(sum(z_axis[i] * plain_y[i] for i in range(3)),
                                   sum(y_axis[i] * plain_y[i] for i in range(3))))
    check = rotation_matrix(pitch, yaw_out, roll)[2]
    if sum(abs(check[i] - z_axis[i]) for i in range(3)) > 1e-3:
        raise RuntimeError("seat rotator does not reproduce the deck normal")
    return [round(pitch, 2), round(yaw_out, 2), round(roll, 2)]


def deck_seat(cx, cy, yaw, scale, hull_data):
    """(seat, None) or (None, rejection reason) for the cell on this hull at the spot. The cell is tilted onto a plane
    fitted to the deck under it (engine decks slope toward the tail) and lifted until nothing pokes through its plate.
    seat: z (plate bottom centre), top (highest cell point), rotation (Unreal pitch, yaw, roll)."""
    deck, vertex_buckets, band = hull_data["deck"], hull_data["vertex_buckets"], hull_data["band"]
    samples = []
    for sx, sy in footprint_samples(cx, cy, yaw, scale):
        height = top_surface(deck, sx, sy)
        if height is None:
            return None, "no surface"
        samples.append((sx, sy, height))
    plane = fit_plane(samples)
    if plane is None:
        return None, "no surface"
    a, b, c = plane
    if math.degrees(math.atan(math.hypot(b, c))) > MAX_DECK_TILT_DEG:
        return None, "tilt"
    lift = max(z - (a + b * x + c * y) for x, y, z in samples)
    a += lift
    gaps = [a + b * x + c * y - z for x, y, z in samples]
    if max(gaps) > MAX_DECK_GAP_CM or sum(gaps) / len(gaps) > MEAN_DECK_GAP_CM:
        return None, "step"
    seat_z = a + b * cx + c * cy
    if not band[0] <= seat_z <= band[1]:
        return None, "deck height"
    height = CELL_MAX[2] * scale
    corners = footprint_corners(cx, cy, yaw, scale)
    top = max(a + b * x + c * y for x, y in corners) + height
    for bx in range(int(math.floor(min(p[0] for p in corners) / 20)) - 1, int(math.floor(max(p[0] for p in corners) / 20)) + 2):
        for by in range(int(math.floor(min(p[1] for p in corners) / 20)) - 1,
                        int(math.floor(max(p[1] for p in corners) / 20)) + 2):
            for vx, vy, vz in vertex_buckets.get((bx, by), []):
                plate = a + b * vx + c * vy
                if not plate + RISE_ABOVE_SEAT_CM < vz < plate + height + RISE_CHECK_EXTRA_CM:
                    continue
                if distance_to_footprint(vx, vy, cx, cy, yaw, scale) <= 1.0:
                    return None, "rise"
    if perched(cx, cy, yaw, scale, deck, (a, b, c)):
        return None, "edge"
    return {"z": seat_z, "top": top, "rotation": seat_rotator(yaw, b, c)}, None


def perched(cx, cy, yaw, scale, deck, plane):
    """True when the deck does not continue around the footprint: the cell would sit on a drum, box or deck edge."""
    a, b, c = plane
    ring = []
    for index in range(PERCH_RING_SAMPLES):
        t = index / PERCH_RING_SAMPLES
        # Walk the footprint outline grown by PERCH_RING_CM.
        half_x = (CELL_MAX[0] - CELL_MIN[0]) * scale / 2 + PERCH_RING_CM
        half_y = (CELL_MAX[1] - CELL_MIN[1]) * scale / 2 + PERCH_RING_CM
        centre_x = (CELL_MAX[0] + CELL_MIN[0]) * scale / 2
        perimeter = 4 * (half_x + half_y)
        distance = t * perimeter
        if distance < 2 * half_x:
            lx, ly = -half_x + distance, -half_y
        elif distance < 2 * half_x + 2 * half_y:
            lx, ly = half_x, -half_y + distance - 2 * half_x
        elif distance < 4 * half_x + 2 * half_y:
            lx, ly = half_x - (distance - 2 * half_x - 2 * half_y), half_y
        else:
            lx, ly = -half_x, half_y - (distance - 4 * half_x - 2 * half_y)
        ring.append(footprint_local(cx, cy, yaw, centre_x + lx, ly))
    dropped = 0
    for x, y in ring:
        height = top_surface(deck, x, y)
        if height is None or a + b * x + c * y - height > PERCH_DROP_CM:
            dropped += 1
    return dropped > PERCH_RING_SAMPLES * PERCH_MAX_DROPPED_FRACTION


def turret_check(cx, cy, yaw, scale, seat, host):
    """(result dict, None) or (None, reason). Margins in tank cm; pitch angles in degrees."""
    hull, hull_scale = host["hull"], host["hull"]["scale"][0]
    for kx, ky, radius in host["keep_outs"]:
        if distance_to_footprint(kx, ky, cx, cy, yaw, scale) < radius:
            return None, "keep-out"
    pivot_x = (host["pivot"][0] - hull["loc"][0]) / hull_scale
    pivot_y = (host["pivot"][1] - hull["loc"][1]) / hull_scale
    near = distance_to_footprint(pivot_x, pivot_y, cx, cy, yaw, scale) * hull_scale
    far = farthest_on_footprint(pivot_x, pivot_y, cx, cy, yaw, scale) * hull_scale
    top = hull["loc"][2] + seat["top"] * hull_scale
    sweep = host["sweep"]
    radius_min, radius_max = near - CLEARANCE_CM, far + CLEARANCE_CM
    lowest_static = sweep.lowest(radius_min, radius_max, max_pitch_depression=float("inf"))
    lowest_level = sweep.lowest(radius_min, radius_max, max_pitch_depression=0.0)
    if lowest_static - top < CLEARANCE_CM or lowest_level - top < CLEARANCE_CM:
        return None, "turret"
    contact = sweep.contact_pitch(radius_min, radius_max, top + CLEARANCE_CM)
    return {"vertical_margin": min(lowest_static, lowest_level) - top, "contact_pitch": contact,
            "radius": (round(near, 1), round(far, 1))}, None


def make_host(label):
    hull, turret, pivot_component, fixed = split_host(HOSTS[label])
    if any(abs(value) > 0.01 for value in hull["rot_pyr"]):
        raise RuntimeError(f"{label}: rotated hull not handled")
    hull_scale = hull["scale"][0]
    pivot = pivot_component["loc"]
    sweep = Sweep(pivot)
    rack_parts = []
    host_rack = None
    for mesh in turret:
        parts, rest = pitch_parts(mesh)
        if asset_name(mesh) in RACK_RIDERS:
            rack_parts.append(mesh)
            continue
        for point in rest:
            sweep.add_static(point)
        for trunnion, pitch_range, points in parts:
            sweep.add_pitched(trunnion, pitch_range, points)
            if pitch_range == RACK:
                host_rack = (trunnion, pitch_range)
    for mesh in rack_parts:
        # Rockets ride the rack: pitch them with it about the rack trunnion (bounds/vertices of the rocket).
        _, rest = pitch_parts(mesh)
        if host_rack is None:
            for point in rest:
                sweep.add_static(point)
            continue
        sweep.add_pitched(host_rack[0], host_rack[1], rest)
    keep_outs = list(KEEP_OUTS.get(asset_name(hull), []))
    for mesh in fixed:
        if mesh["component"] == "Flag":
            # The banner cloth flies wide above the crew; only its pole stands on the deck at the component origin.
            keep_outs.append(((mesh["loc"][0] - hull["loc"][0]) / hull_scale, (mesh["loc"][1] - hull["loc"][1]) / hull_scale,
                              FLAG_POLE_KEEP_OUT_CM / hull_scale))
            continue
        keep_outs.append(((mesh["bounds_center"][0] - hull["loc"][0]) / hull_scale,
                          (mesh["bounds_center"][1] - hull["loc"][1]) / hull_scale,
                          (math.hypot(*mesh["bounds_extent"][:2]) + CLEARANCE_CM) / hull_scale))
    return {"label": label, "family": ELIGIBLE[label], "hull": hull, "pivot": pivot, "sweep": sweep,
            "keep_outs": keep_outs}


def hull_data_for(host):
    hull = host["hull"]
    deck, vertex_buckets = build_deck(hull)
    hull_scale = hull["scale"][0]
    pivot_z_local = (host["pivot"][2] - hull["loc"][2]) / hull_scale
    band = (pivot_z_local - DECK_BAND_BELOW_PIVOT_CM / hull_scale, pivot_z_local + DECK_BAND_ABOVE_PIVOT_CM / hull_scale)
    return {"deck": deck, "vertex_buckets": vertex_buckets, "band": band, "hull_scale": hull_scale}


def solve_family(family, hosts, scale_factor=1.0):
    """One shared hull-local (x, y, yaw) for every host of the family; seat per hull mesh."""
    hull_paths = sorted({asset_path(host["hull"]) for host in hosts})
    hull_data = {path: hull_data_for(next(h for h in hosts if asset_path(h["hull"]) == path)) for path in hull_paths}
    world_scale = FAMILIES[family]["scale"] * scale_factor
    reference = hosts[0]
    hull_scale = reference["hull"]["scale"][0]
    scale = world_scale / hull_scale
    vertices = MESHES[asset_path(reference["hull"])]["vertices"]
    min_x = min(v[0] for v in vertices)
    max_y = max(abs(v[1]) for v in vertices)
    pivot_x = (reference["pivot"][0] - reference["hull"]["loc"][0]) / hull_scale
    rejections = {}
    best = None
    x = min_x + 10.0
    while x < pivot_x:
        y = -max_y
        while y <= max_y:
            for yaw in YAWS:
                candidate, reason = evaluate_family(x, y, yaw, scale, hosts, hull_data)
                if candidate is None:
                    rejections[reason] = rejections.get(reason, 0) + 1
                    continue
                if best is None or candidate["score"] > best["score"]:
                    best = candidate
            y += GRID_STEP_CM
        x += GRID_STEP_CM
    return best, rejections, hull_data, scale


def evaluate_family(x, y, yaw, scale, hosts, hull_data):
    seats = {}
    for path, data in hull_data.items():
        seat, reason = deck_seat(x, y, yaw, scale, data)
        if seat is None:
            return None, reason
        seats[path] = seat
    checks = {}
    for host in hosts:
        result, reason = turret_check(x, y, yaw, scale, seats[asset_path(host["hull"])], host)
        if result is None:
            return None, reason
        checks[host["label"]] = result
    # Score: the gun must dip as far as possible before touching the cell (None = never), then a clear vertical gap,
    # then centre line, then the terminal box toward the turret (yaw 0).
    contacts = [check["contact_pitch"] for check in checks.values() if check["contact_pitch"] is not None]
    worst_contact = max(contacts) if contacts else -90.0
    vertical = min(check["vertical_margin"] for check in checks.values())
    score = -worst_contact * 4.0 + min(vertical, 40.0) - abs(y) * 0.5 - (0.0 if yaw == 0.0 else 2.0)
    return {"score": score, "x": x, "y": y, "yaw": yaw, "seats": seats, "checks": checks}, None


def hull_contact_pitch(host, x, y, yaw, scale, data):
    """Most raised pitch at which a pitching part already touches the bare hull top under the footprint."""
    hull, hull_scale = host["hull"], host["hull"]["scale"][0]
    pivot_x = (host["pivot"][0] - hull["loc"][0]) / hull_scale
    pivot_y = (host["pivot"][1] - hull["loc"][1]) / hull_scale
    best = None
    for sx, sy in footprint_samples(x, y, yaw, scale):
        height = top_surface(data["deck"], sx, sy)
        if height is None:
            continue
        radius = math.hypot(sx - pivot_x, sy - pivot_y) * hull_scale
        contact = host["sweep"].contact_pitch(radius, radius, hull["loc"][2] + height * hull_scale)
        if contact is not None and (best is None or contact > best):
            best = contact
    return best


def draw_topdown(path, data, hosts, placement, scale):
    """Height map of the hull top (hull-local, X up the image = forward) with the footprint, pivot and keep-outs."""
    vertices = MESHES[path]["vertices"]
    min_x, max_x = min(v[0] for v in vertices), max(v[0] for v in vertices)
    min_y, max_y = min(v[1] for v in vertices), max(v[1] for v in vertices)
    width = int((max_y - min_y) / TOPDOWN_CM_PER_PIXEL) + 1
    height = int((max_x - min_x) / TOPDOWN_CM_PER_PIXEL) + 1
    band = data["band"]
    image = Image.new("RGB", (width, height), (20, 20, 30))
    pixels = image.load()
    for row in range(height):
        x = max_x - row * TOPDOWN_CM_PER_PIXEL
        for column in range(width):
            y = min_y + column * TOPDOWN_CM_PER_PIXEL
            z = top_surface(data["deck"], x, y)
            if z is None:
                continue
            shade = int(max(0.0, min(1.0, (z - band[0] + 30.0) / (band[1] - band[0] + 60.0))) * 220) + 20
            pixels[column, row] = (shade, shade, shade) if band[0] <= z <= band[1] else (shade // 2, shade // 2, shade)
    draw = ImageDraw.Draw(image)

    def to_pixel(px, py):
        return (py - min_y) / TOPDOWN_CM_PER_PIXEL, (max_x - px) / TOPDOWN_CM_PER_PIXEL

    host = hosts[0]
    hull_scale = data["hull_scale"]
    pivot = ((host["pivot"][0] - host["hull"]["loc"][0]) / hull_scale, (host["pivot"][1] - host["hull"]["loc"][1]) / hull_scale)
    pcx, pcy = to_pixel(*pivot)
    draw.ellipse([pcx - 3, pcy - 3, pcx + 3, pcy + 3], fill=(255, 60, 60))
    for kx, ky, radius in host["keep_outs"]:
        kcx, kcy = to_pixel(kx, ky)
        r = radius / TOPDOWN_CM_PER_PIXEL
        draw.ellipse([kcx - r, kcy - r, kcx + r, kcy + r], outline=(255, 160, 0))
    if placement is not None:
        corners = [to_pixel(*corner) for corner in footprint_corners(placement["x"], placement["y"], placement["yaw"], scale)]
        draw.polygon(corners, outline=(60, 255, 90))
        box = footprint_local(placement["x"], placement["y"], placement["yaw"], CELL_MAX[0] * scale, 0.0)
        draw.line([to_pixel(placement["x"], placement["y"]), to_pixel(*box)], fill=(60, 255, 90))
    (OUT / "topdown").mkdir(exist_ok=True)
    image = image.resize((width * 2, height * 2), Image.NEAREST)
    image.save(OUT / "topdown" / (path.split("/")[-1] + ".png"))


def main():
    hosts_by_family = {}
    for label in ELIGIBLE:
        host = make_host(label)
        hosts_by_family.setdefault(host["family"], []).append(host)
    placements = {}
    lines = []
    for family, hosts in hosts_by_family.items():
        best, rejections, hull_data, scale = solve_family(family, hosts)
        lines.append(f"== {family} scale={scale:.3f} rejections={rejections}")
        if best is None and len({asset_path(h["hull"]) for h in hosts}) > 1:
            # The variants' hulls differ too much for one shared spot: one spot per hull mesh.
            lines.append("   no shared spot; solving per hull mesh")
            groups = []
            for path in sorted({asset_path(h["hull"]) for h in hosts}):
                hull_hosts = [h for h in hosts if asset_path(h["hull"]) == path]
                hull_best, hull_rejections, hull_hull_data, hull_scale = solve_family(family, hull_hosts)
                lines.append(f"   {path.split('/')[-1]} rejections={hull_rejections}")
                for factor in SHRINK_FACTORS:
                    if hull_best is not None:
                        break
                    # A gun or projector hangs low over this deck: a smaller cell slips under it.
                    hull_best, hull_rejections, hull_hull_data, hull_scale = solve_family(family, hull_hosts, factor)
                    lines.append(f"   {path.split('/')[-1]} at {factor:.2f} size rejections={hull_rejections}")
                groups.append((family, hull_hosts, hull_best, hull_hull_data, hull_scale))
        else:
            groups = [(family, hosts, best, hull_data, scale)]
        for _, group_hosts, group_best, group_data, group_scale in groups:
            report_group(lines, placements, group_hosts, group_best, group_data, group_scale)
    finish(lines, placements)


def report_group(lines, placements, hosts, best, hull_data, scale):
    for path, data in hull_data.items():
        draw_topdown(path, data, [h for h in hosts if asset_path(h["hull"]) == path], best, scale)
    if best is None:
        lines.append(f"   NO SPOT ({','.join(h['label'] for h in hosts)})")
        return
    for path, seat in best["seats"].items():
        placements[path] = {"location": [round(best["x"], 1), round(best["y"], 1), round(seat["z"], 1)],
                            "rotation": seat["rotation"], "scale": round(scale, 3)}
        lines.append(f"   {path.split('/')[-1]:50s} loc=({best['x']:.0f},{best['y']:.0f},{seat['z']:.1f}) "
                     f"rot(p,y,r)={seat['rotation']}")
    for host in hosts:
        check = best["checks"][host["label"]]
        deck_contact = hull_contact_pitch(host, best["x"], best["y"], best["yaw"], scale,
                                          hull_data[asset_path(host["hull"])])
        lines.append(f"   {host['label']:28s} radius={check['radius']} vertical_margin={check['vertical_margin']:.1f}"
                     f" gun_touches_cell_at={check['contact_pitch']} gun_touches_bare_deck_at={deck_contact}")


def finish(lines, placements):
    report = "\n".join(lines)
    print(report)
    (OUT / "solve_report.txt").write_text(report)
    existing_path = TOOLS / "repair_cell_placements.json"
    existing = json.load(open(existing_path)) if existing_path.exists() else {}
    output = {"placements": placements, "excluded_classes": existing.get("excluded_classes", [])}
    (OUT / "solved_placements.json").write_text(json.dumps(output, indent=1))
    print(f"wrote {OUT / 'solved_placements.json'} ({len(placements)} hull meshes)")


if __name__ == "__main__":
    main()
