"""The track loop of TrackLinkPath.cpp in Python, for any gear.json. Side view: x forward, z up, centimetres of the mesh."""
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__)).replace("\\", "/") + "/"
DATA = HERE + "../../../Saved/TrackFleet/"
STEP, SLACK, SAG_SPAN = math.pi / 12, 2.0, 170.0


def load(gear):
    return json.load(open(HERE + "gears/%s/gear.json" % gear))


def facts(mesh_path):
    return json.load(open(DATA + "facts/%s.json" % mesh_path.split("/")[-1]))


def circles(spec, side="left", moved=None):
    """[(x, z, radius to the middle of the track, role)] in the order of the axles. moved: extra height per axle index."""
    known = facts(spec["meshes"][0])["axles"]
    out = []
    for i, axle in enumerate(spec["axles"]):
        x, _, z = known[axle[side]]["at"]
        r = axle["radius"] + (0 if axle["role"] == "Steered" else spec["track_thickness"] / 2)
        out.append((x, z + (moved or {}).get(i, 0.0), r, axle["role"]))
    return out


def tangent_normal(a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    d = max(1e-6, math.hypot(dx, dy))
    ax, ay = dx / d, dy / d
    s = max(-1.0, min(1.0, (a[2] - b[2]) / d))
    c = math.sqrt(1 - s * s)
    return ax * s - ay * c, ay * s + ax * c


def arc(points, c, n_in, n_out):
    turn = math.atan2(n_in[1] * n_out[0] - n_in[0] * n_out[1], n_in[0] * n_out[0] + n_in[1] * n_out[1])
    if turn < -math.pi / 2:
        turn += 2 * math.pi
    if turn <= 1e-4:
        mx, my = n_in[0] + n_out[0], n_in[1] + n_out[1]
        m = math.hypot(mx, my)
        points.append((c[0] + mx / m * c[2], c[1] + my / m * c[2]))
        return
    a0, steps = math.atan2(n_in[1], n_in[0]), max(1, math.ceil(turn / STEP))
    points += [(c[0] + math.cos(a0 - turn * k / steps) * c[2], c[1] + math.sin(a0 - turn * k / steps) * c[2]) for k in range(steps + 1)]


def over_line(c, back, front):
    t = (c[0] - back[0]) / max(1.0, front[0] - back[0])
    return c[1] + c[2] - (back[1] + back[2] + (front[1] + front[2] - back[1] - back[2]) * t)


def hang(sag, back, front, x):
    """How far a run between two supports hangs down at x."""
    span = max(1.0, front[0] - back[0])
    t = (x - back[0]) / span
    return 4 * t * (1 - t) * sag * (span / SAG_SPAN) ** 2


def is_out_of_reach(c, back, front, sag):
    return over_line(c, back, front) < -max(SLACK, hang(sag, back, front, c[0]))


def supports(all_circles, sag):
    lower = [c for c in all_circles if c[3] in ("Road", "End")]
    rollers = [c for c in all_circles if c[3] == "ReturnRoller"]
    out = [lower[-1]]
    for wheel in sorted(rollers or lower[1:-1], key=lambda c: c[0]):
        while len(out) > 1 and is_out_of_reach(out[-1], out[-2], wheel, sag):
            out.pop()
        out.append(wheel)
    while len(out) > 1 and is_out_of_reach(out[-1], out[-2], lower[0], sag):
        out.pop()
    return lower, out + [lower[0]]


def free_sag(all_circles, back, front):
    out = 1e9
    for c in all_circles:
        t = (c[0] - back[0]) / max(1.0, front[0] - back[0])
        if c[3] != "Steered" and 0 < t < 1:
            out = min(out, max(0.0, -over_line(c, back, front)) / (4 * t * (1 - t)))
    return out


def loop(all_circles, sag):
    lower, upper = supports(all_circles, sag)
    points = []
    first = n_in = tangent_normal(upper[-2], lower[0])
    here = lower[0]
    for c in lower[1:]:
        n_out = tangent_normal(here, c)
        arc(points, here, n_in, n_out)
        n_in, here = n_out, c
    for back, c in zip(upper, upper[1:]):
        n_out = tangent_normal(here, c)
        arc(points, here, n_in, n_out)
        n_in, here = n_out, c
        start, end = points[-1], (c[0] + n_in[0] * c[2], c[1] + n_in[1] * c[2])
        span = math.dist(start, end)
        if span >= 40:
            depth = min(free_sag(all_circles, back, c), sag * min(2.0, (span / SAG_SPAN) ** 2))
            points += [(start[0] + (end[0] - start[0]) * t, start[1] + (end[1] - start[1]) * t - 4 * t * (1 - t) * depth) for t in (0.25, 0.5, 0.75)]
    points.append((here[0] + first[0] * here[2], here[1] + first[1] * here[2]))
    return points


def links(points, count, travelled=0.0):
    """[(x, z, dir_x, dir_z)] per link, and the pitch."""
    at = [0.0]
    for a, b in zip(points, points[1:]):
        at.append(at[-1] + math.dist(a, b))
    pitch = at[-1] / count

    def joint(s):
        s %= at[-1]
        i = max(k for k in range(len(at) - 1) if at[k] <= s)
        t = (s - at[i]) / max(1e-9, at[i + 1] - at[i])
        return tuple(points[i][k] + (points[i + 1][k] - points[i][k]) * t for k in (0, 1))

    out = []
    for i in range(count):
        a, b = joint(travelled + i * pitch), joint(travelled + (i + 1) * pitch)
        d = max(1e-6, math.dist(a, b))
        out.append(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (b[0] - a[0]) / d, (b[1] - a[1]) / d))
    return out, pitch


def rest(spec, side="left"):
    return links(loop(circles(spec, side), spec["upper_run_sag"]), spec["links_per_side"])


def link_shapes(gear, spec):
    """The modelled links of a gear, one or two; with two of them the odd links get the first and the even ones the second."""
    names = ["link.json"] + ([spec["alternate_link"]] if spec.get("alternate_link") else [])
    return [json.load(open(HERE + "gears/%s/%s" % (gear, name))) for name in names]
