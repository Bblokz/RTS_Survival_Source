"""Sweep exported wheel geometry against the actual hull skin, without Unreal."""
import argparse
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.spatial import ConvexHull


HERE = Path(__file__).resolve().parent
FACTS = HERE.parents[2] / "Saved/WheelFleet/facts"
SURFACE_STEP = 0.75  # cm along any triangle edge
STEER_STEP = math.radians(0.125)
EXPORT_ROUNDING = 0.02  # cm
INNER_ALLOWANCE = 2.0  # only on the already-intersecting inboard hull, cm
REPORT_CLEARANCE = 6.0  # distances beyond this do not affect the fit


def say(*parts):
    print("ZZ", *parts, flush=True)


def load_facts(asset):
    return json.loads((FACTS / (asset.rsplit("/", 1)[-1] + ".json")).read_text(encoding="utf-8"))


def samples(triangles):
    """Triangular lattices include edges, even across a large mudguard face."""
    clouds = []
    for triangle in triangles:
        edges = triangle - np.roll(triangle, 1, axis=0)
        divisions = max(1, math.ceil(np.linalg.norm(edges, axis=1).max() / SURFACE_STEP))
        u, v = np.triu_indices(divisions + 1)
        clouds.append(triangle[0] + (u / divisions)[:, None] * (triangle[1] - triangle[0])
                      + ((v - u) / divisions)[:, None] * (triangle[2] - triangle[0]))
    return np.unique(np.concatenate(clouds).round(6), axis=0)


def grid(lo, hi, step):
    """Include both limits and the reference pose, even for an uneven interval."""
    return np.unique(np.r_[np.linspace(lo, hi, max(1, math.ceil((hi - lo) / step - 1e-8)) + 1), 0.0])


def yaw(turn):
    cos, sin = math.cos(turn), math.sin(turn)
    return np.array([[cos, sin, 0], [-sin, cos, 0], [0, 0, 1]])


class Wheel:
    def __init__(self, chassis, hull, axle, side, spec):
        self.name = axle[side]
        self.centre = np.array(axle[side + "_centre"])
        self.steers = axle["role"] == "Steered"
        points = np.array(chassis["points"])
        bone = np.asarray(chassis["bone"]) == chassis["bone_names"].index(self.name)
        faces = np.array(chassis["tris"])
        # In-place gears (with "bodies") take the whole faces of the wheel; the trial insists on clean ones.
        tolerance = 1.5 if "bodies" in spec else 0.02
        if "bodies" not in spec and np.any(np.any(bone[faces], axis=1) != np.all(bone[faces], axis=1)):
            raise ValueError(f"{self.name} has triangles shared with other bones")
        self.triangles = points[faces[bone[faces].all(axis=1)]]
        local = points[bone] - self.centre
        radius = np.hypot(local[:, 0], local[:, 2])
        self.ground = self.centre[2] - axle["radius"]
        if abs(self.ground - spec["ground_z"]) > tolerance or abs(radius.max() - axle["radius"]) > tolerance:
            raise ValueError(f"{self.name}: radius or ground disagrees with exported tread")
        self.tread_above_ground = points[bone, 2].min() - self.ground

        # Sweeping the convex radial profile around the axle encloses the exported tyre
        # at every roll phase, including between its faceted tread vertices.
        profile = np.concatenate([np.column_stack((sign * radius, local[:, 1])) for sign in (-1, 1)])
        planes = ConvexHull(profile).equations
        self.planes = planes[planes[:, 0] >= 0]
        self.reference_planes = ConvexHull(local).equations
        self.radial_bound = radius.max() + REPORT_CLEARANCE
        self.axial_bound = abs(local[:, 1]).max() + REPORT_CLEARANCE
        self.horizontal_bound = np.hypot(radius.max(), abs(local[:, 1]).max())

        # This box only selects triangles for the diagnostic search. Depth comes from
        # points on those triangles, tested against the tyre profile.
        reach = self.horizontal_bound + REPORT_CLEARANCE
        box_min = self.centre - [reach, reach, self.radial_bound + spec["max_droop"]]
        box_max = self.centre + [reach, reach, self.radial_bound + max(20, spec["max_compression"])]
        nearby = hull[((hull.max(axis=1) >= box_min) & (hull.min(axis=1) <= box_max)).all(axis=1)]
        cloud = samples(nearby)
        cloud = cloud[((cloud >= box_min) & (cloud <= box_max)).all(axis=1)]
        self.points = cloud - self.centre
        self.outboard_limit = spec["inboard_contact_y"]
        self.lateral_distance = np.abs(cloud[:, 1])
        self.outer = self.lateral_distance > self.outboard_limit
        self.baseline = self.depths(self.points, 0)
        # The static faceted tyre envelope gives a reference with its authored roll phase.
        reference = np.full(len(cloud), np.inf)
        for normal_x, normal_y, normal_z, offset in self.reference_planes:
            x, y, z = self.points.T
            np.minimum(reference, -(x * normal_x + y * normal_y + z * normal_z + offset), out=reference)
        self.reference = max(0.0, reference.max())

    def depths(self, local, travel):
        x, y, z = local.T
        radial = np.hypot(x, z - travel)
        # Inside a convex profile the closest boundary is the closest support plane.
        # A negative value is a lower bound on clearance to the envelope.
        depth = np.full(len(y), np.inf)
        for radial_normal, y_normal, offset in self.planes:
            np.minimum(depth, -(radial * radial_normal + y * y_normal + offset), out=depth)
        return depth

    def sweep(self, droop, compression, lock, *, guard_band=0.0, fixed_travel=None, angles=None):
        """Return peak depth, added inboard overlap and minimum outboard clearance."""
        if angles is None:
            angles = grid(-lock, lock, STEER_STEP) if self.steers else [0.0]
        peak, added, outer = 0.0, 0.0, -REPORT_CLEARANCE
        worst_guard = (0.0, 0.0)
        x, y, z = self.points.T
        # Every profile plane has a non-negative radial normal. At fixed yaw,
        # depth is greatest at the travel that brings axle Z closest to each
        # hull sample. Clamping to both stops covers the whole travel interval.
        travel = np.clip(z, -droop, compression) if fixed_travel is None else np.full(len(z), fixed_travel)
        # A guard point near the mask boundary can be covered by an inboard sample.
        guard_surface = self.lateral_distance > self.outboard_limit - guard_band
        for angle in angles:
            cos, sin = math.cos(angle), math.sin(angle)
            lateral = y * cos - x * sin
            forward = x * cos + y * sin
            near = (abs(lateral) < self.axial_bound) & (abs(forward) < self.radial_bound)
            local = np.column_stack((forward[near], lateral[near], z[near]))
            outer_mask = self.outer[near]
            guard_mask = guard_surface[near]
            baseline = np.maximum(0, self.baseline[near])
            offset = travel[near]
            depth = self.depths(local, offset)
            peak = max(peak, np.max(depth, initial=0))
            added = max(added, np.max((depth - baseline)[~outer_mask], initial=0))
            guard_depths = depth[guard_mask]
            if len(guard_depths):
                worst = np.argmax(guard_depths)
                guard = guard_depths[worst]
                if guard > outer:
                    outer, worst_guard = guard, (offset[guard_mask][worst], math.degrees(angle))
        return peak, added, -outer, worst_guard

    def posed(self, travel, angle):
        if not self.steers:
            angle = 0
        return (self.triangles - self.centre) @ yaw(angle) + self.centre + [0, 0, travel]


def clear(result, reserve):
    _, added, clearance, _ = result
    return added <= INNER_ALLOWANCE and clearance >= reserve


def axial_limits(wheels, droop, compression, lock, reserve, band):
    """Report the last fitting increment with the other setting fixed."""
    # Adding upward travel cannot improve the worst fit over the full interval.
    # Find the last safe step without repeating the sweep for each 0.25 cm.
    safe_step, fail_step = 0, math.floor((20 - compression) / 0.25) + 1
    while fail_step - safe_step > 1:
        step = (safe_step + fail_step) // 2
        trial = compression + step * 0.25
        if all(clear(wheel.sweep(droop, trial, lock, guard_band=band), reserve) for wheel in wheels):
            safe_step = step
        else:
            fail_step = step
    travel_limit = compression + safe_step * 0.25
    if not wheels[0].steers:
        return travel_limit, 0.0
    steer_limit = math.degrees(lock)
    for trial in np.arange(steer_limit + 0.125, 20.01, 0.125):
        angle = math.radians(trial)
        if not all(clear(wheel.sweep(droop, compression, angle, angles=[-angle, angle], guard_band=band), reserve)
                   for wheel in wheels):
            break
        steer_limit = trial
    return travel_limit, steer_limit


def picture(path, title, hull, wheels, spec, top):
    axes = [0, 1] if top else [0, 2]
    depth_axis = 2 if top else 1
    lock, droop, bump = (spec[key] for key in ("max_steer_angle", "max_droop", "max_compression"))
    panels = [(0, 0), (bump, -lock), (bump, lock), (-droop, -lock), (-droop, lock)]
    width, height = 750, 355
    image = Image.new("RGB", (width * 2, height * 3), "#141c25")
    draw = ImageDraw.Draw(image)
    font = ImageFont.load_default(size=17)
    scale = 1.04

    for index, (travel, angle) in enumerate(panels):
        x0, y0 = (index % 2) * width, (index // 2) * height
        draw.rectangle((x0 + 8, y0 + 8, x0 + width - 8, y0 + height - 8), fill="#1e2935")
        label = "Reference pose" if index == 0 else f"{travel:+.1f} cm  /  {math.degrees(angle):+.1f} degrees"
        draw.text((x0 + 23, y0 + 20), label, fill="#ecf1f6", font=font)
        z_base = y0 + (height / 2 + 20 if top else height - 49)
        origin = np.array([x0 + width / 2, z_base])
        if not top:
            ground = z_base - spec["ground_z"] * scale
            draw.line((x0 + 35, ground, x0 + width - 35, ground), fill="#87919d", width=1)
        posed = [wheel.posed(travel, angle) for wheel in wheels]
        tyre = np.concatenate(posed)
        # Crop the side drawing to the running gear and lower hull.
        shown_hull = hull if top else hull[hull[:, :, 2].max(axis=1) < 235]
        triangles = np.concatenate((shown_hull, tyre))
        projected = (origin + triangles[:, :, axes] * [scale, -scale]).astype(int)
        depths = triangles[:, :, depth_axis].mean(axis=1) * (1 if top else -1)
        normals = np.cross(shown_hull[:, 1] - shown_hull[:, 0], shown_hull[:, 2] - shown_hull[:, 0])
        facing = abs(normals @ np.array([0.24, -0.60, 0.76])) / np.maximum(1e-10, np.linalg.norm(normals, axis=1))
        shades = (55 + 62 * facing).astype(int)
        for row in np.argsort(depths):
            polygon = [tuple(point) for point in projected[row]]
            if row < len(shown_hull):
                grey = int(shades[row])
                draw.polygon(polygon, fill=(grey, grey + 17, grey + 24))
            else:
                draw.polygon(polygon, fill="#d89152", outline="#9f613e")
        if top:
            for wheel in posed:
                outline = origin + wheel.reshape(-1, 3)[:, axes] * [scale, -scale]
                outline = outline[ConvexHull(outline).vertices]
                for start, end in zip(outline, np.roll(outline, -1, axis=0)):
                    length = np.linalg.norm(end - start)
                    for offset in range(0, math.ceil(length), 8):
                        a = start + (end - start) * (offset / length)
                        b = start + (end - start) * min(1.0, (offset + 4) / length)
                        draw.line((tuple(a), tuple(b)), fill="#e2a56d", width=1)

    draw.text((width + 25, height * 2 + 24), title, fill="#ecf1f6", font=font)
    draw.text((width + 25, height * 2 + 58), "Hull / mudguards in grey, tyres in orange",
              fill="#b5bfca", font=font)
    draw.text((width + 25, height * 2 + 88), "X forward to the right.",
              fill="#b5bfca", font=font)
    if top:
        draw.text((width + 25, height * 2 + 118), "Dashed outlines show the tyres under the bodywork.",
                  fill="#b5bfca", font=font)
    image.save(path)


def fleet_hull(chassis, spec, name):
    """The bodywork of one vehicle plus whatever the chassis mesh has besides wheels (frame, cab)."""
    body = load_facts(name)
    wheels = {chassis["bone_names"].index(axle[side]) for axle in spec["axles"] for side in ("left", "right")}
    points, faces = np.array(chassis["points"]), np.array(chassis["tris"])
    own = np.array([not wheels.intersection(row) for row in np.array(chassis["bone"])[faces].tolist()])
    parts = [points[faces[own]]] + ([np.array(body["points"])[np.array(body["tris"])]] if body["tris"] else [])
    hull = np.concatenate(parts)
    # Only what a wheel can reach: cargo and turrets above it cost minutes and say nothing.
    centres = np.array([axle[side + "_centre"] for axle in spec["axles"] for side in ("left", "right")])
    reach = max(axle["radius"] for axle in spec["axles"]) + 35
    lo, hi = hull.min(axis=1), hull.max(axis=1)
    near = np.any([((hi >= c - reach) & (lo <= c + reach)).all(axis=1) for c in centres], axis=0)
    return hull[near]


def deepest(wheel, droop, compression, lock):
    """How deep the tyre gets into any metal beyond its depth at rest, and into metal outside the inboard zone."""
    if len(wheel.points) == 0:
        return 0.0, 0.0
    peak, _, outer, _ = wheel.sweep(droop, compression, lock)
    return max(0.0, peak - max(0.0, wheel.baseline.max())), max(0.0, -outer)


def check_fleet(folder, spec, gear, *, pictures=True):
    """In-place gears: at full travel and lock the tyre may enter the bodywork no deeper than on the trial Puma the
    owner approved (8.5 cm behind the skin, 4 cm at the mudguards), or than the old clips steer it in."""
    global SURFACE_STEP, STEER_STEP
    SURFACE_STEP, STEER_STEP = 2.0, math.radians(2.0)
    if not spec["bodies"]:
        raise ValueError("an in-place gear needs at least one body to check")
    accept = spec.get("accept", {})
    if not isinstance(accept, dict) or any(not isinstance(reason, str) or not reason.strip()
                                           for reason in accept.values()):
        raise ValueError("accept must give a non-empty reason for each 'Body_... wheel' exception")
    chassis = load_facts(spec["meshes"][0])
    clips = json.loads((FACTS / "old_clips.json").read_text())[spec["meshes"][0].rsplit("/", 1)[-1]]
    passed, seen = True, {}
    for index, name in enumerate(spec["bodies"]):
        hull = fleet_hull(chassis, spec, name)
        key = hull.tobytes()
        if key not in seen:
            wheels = [Wheel(chassis, hull, axle, side, spec) for axle in spec["axles"] for side in ("left", "right")]
            rows = []
            for wheel in wheels:
                old_lock = max((clip.get(wheel.name, [0])[0] for clip in clips.values()), default=0)
                now = deepest(wheel, spec["max_droop"], spec["max_compression"], spec["max_steer_angle"])
                steers, wheel.steers = wheel.steers, True
                old = deepest(wheel, 0.0, 0.0, math.radians(old_lock))
                wheel.steers = steers
                rows.append((wheel.name, now, old, old_lock))
            seen[key] = rows
        for wheel_name, now, old, old_lock in seen[key]:
            label = f"{name} {wheel_name}"
            okay = all(a <= max(limit, b) for a, b, limit in zip(now, old, (8.5, 4.0)))
            reason = accept.get(label)
            passed &= okay or reason is not None
            result = "PASS" if okay else f"ACCEPTED ({reason})" if reason else "FAIL"
            say(f"{label}: beyond rest {now[0]:.1f} cm (old clips {old[0]:.1f}), outside {now[1]:.1f} (old {old[1]:.1f}),"
                f" old lock {old_lock:.0f} deg {result}")
        if pictures and index == 0:
            for view in ("side", "top"):
                shown = hull if len(hull) < 20000 else hull[::len(hull) // 20000 + 1]
                picture(folder / (view + ".png"), f"{gear} / {view}", shown, wheels, spec, view == "top")
    say("PASS" if passed else "FAIL", gear)
    return 0 if passed else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gear", nargs="?", default="Puma")
    parser.add_argument("--limits", action="store_true", help="also find independent limits per axle")
    parser.add_argument("--no-pictures", action="store_true", help="check without rewriting side.png and top.png")
    args = parser.parse_args()
    folder = HERE / "gears" / args.gear
    spec = json.loads((folder / "gear.json").read_text(encoding="utf-8"))
    if "bodies" in spec:
        return check_fleet(folder, spec, args.gear, pictures=not args.no_pictures)
    if len(spec["meshes"]) != 1:
        raise ValueError("the clearance check requires one chassis and matching hull export")
    chassis, body = load_facts(spec["meshes"][0]), load_facts(spec["hull"])
    hull = np.asarray(body["points"])[body["tris"]]
    pairs = [[Wheel(chassis, hull, axle, side, spec) for side in ("left", "right")] for axle in spec["axles"]]
    wheels = [wheel for pair in pairs for wheel in pair]
    droop, compression, lock = (spec[key] for key in ("max_droop", "max_compression", "max_steer_angle"))
    # Subtriangles have edges <= SURFACE_STEP. The farthest point from a vertex is
    # at most step/sqrt(3). Steering between samples can move the tyre a further half step.
    band = SURFACE_STEP / math.sqrt(3)
    reserve = band + max(w.horizontal_bound for w in wheels) * STEER_STEP / 2 + EXPORT_ROUNDING
    say(f"{args.gear}: ground Z={spec['ground_z']:+.2f} cm, +{compression:g}/-{droop:g} cm,"
        f" lock +/-{math.degrees(lock):.2f} deg, require {reserve:.2f} cm sampled guard clearance")
    for wheel in wheels:
        say(f"{wheel.name}: rest depth {wheel.reference:.2f} cm,"
            f" roll envelope {max(0, wheel.baseline.max()):.2f} cm, tread {wheel.tread_above_ground:.2f} cm above ground")
    passed = True
    for axle, pair in enumerate(pairs, 1):
        results = [wheel.sweep(droop, compression, lock, guard_band=band) for wheel in pair]
        for wheel, result in zip(pair, results):
            peak, added, clearance, pose = result
            okay = clear(result, reserve)
            passed &= okay
            corner_clearances = [wheel.sweep(droop, compression, lock, fixed_travel=height, angles=[angle],
                                             guard_band=band)[2]
                                 for height in (-droop, compression)
                                 for angle in ((-lock, lock) if wheel.steers else (0.0,))]
            say(f"{wheel.name}: peak {peak:.2f} cm, added inboard {added:.2f} cm,"
                f" sampled guard clearance >= {clearance:.2f} cm at {pose[0]:+.2f} cm/{pose[1]:+.2f} deg"
                f" {'PASS' if okay else 'FAIL'}, corner clearances cm"
                f" {[round(float(value), 2) for value in corner_clearances]}")
        if args.limits and all(clear(result, reserve) for result in results):
            travel, steer = axial_limits(pair, droop, compression, lock, reserve, band)
            say(f"axle {axle}: +{travel:.2f} cm at selected lock, +/-{steer:.3f} deg at selected travel")
    if not args.no_pictures:
        for name in ("side", "top"):
            path = folder / (name + ".png")
            picture(path, args.gear + " / " + name, hull, wheels, spec, name == "top")
            say("wrote", path)
    say("PASS" if passed else "FAIL", args.gear)
    return 0 if passed else 1


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as error:
        say("FAILED", error)
        raise
