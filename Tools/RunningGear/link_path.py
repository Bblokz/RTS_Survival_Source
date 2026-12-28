"""The track loop of TrackLinkPath.cpp in Python: gives the link bones their place in the reference pose."""
import math

AXLES = [(247.45, 75.53), (181.19, 53.14), (128.32, 48.86), (75.16, 48.86), (21.89, 48.86), (-30.87, 48.86),
         (-84.55, 48.86), (-136.89, 48.86), (-190.99, 48.86), (-250.19, 54.37)]
THICKNESS = 4.6
R_ROAD, R_SPROCKET, R_IDLER = 38.75 + THICKNESS / 2, 42.5, 34.2 + THICKNESS / 2
SAG, LINKS, STEP = 4.0, 96, math.pi / 12


def radius(i):
    return R_SPROCKET if i == 0 else R_IDLER if i == len(AXLES) - 1 else R_ROAD


def tangent_normal(c0, r0, c1, r1):
    dx, dy = c1[0] - c0[0], c1[1] - c0[1]
    d = math.hypot(dx, dy)
    ax, ay = dx / d, dy / d
    s = max(-1.0, min(1.0, (r0 - r1) / d))
    c = math.sqrt(1 - s * s)
    return ax * s - ay * c, ay * s + ax * c


def arc(points, c, r, n_in, n_out):
    turn = math.atan2(n_in[1] * n_out[0] - n_in[0] * n_out[1], n_in[0] * n_out[0] + n_in[1] * n_out[1])
    if turn < -math.pi / 2:
        turn += 2 * math.pi
    if turn <= 1e-4:
        mx, my = n_in[0] + n_out[0], n_in[1] + n_out[1]
        m = math.hypot(mx, my)
        points.append((c[0] + mx / m * r, c[1] + my / m * r))
        return
    a0, steps = math.atan2(n_in[1], n_in[0]), max(1, math.ceil(turn / STEP))
    points += [(c[0] + math.cos(a0 - turn * k / steps) * r, c[1] + math.sin(a0 - turn * k / steps) * r)
               for k in range(steps + 1)]


def build_loop():
    n, points = len(AXLES), []
    to_sprocket = tangent_normal(AXLES[3], R_ROAD, AXLES[0], R_SPROCKET)
    n_in = to_sprocket
    for i in range(n - 1):
        n_out = tangent_normal(AXLES[i], radius(i), AXLES[i + 1], radius(i + 1))
        arc(points, AXLES[i], radius(i), n_in, n_out)
        n_in = n_out
    here = n - 1
    for i in list(range(n - 2, 2, -1)) + [0]:
        n_out = tangent_normal(AXLES[here], radius(here), AXLES[i], radius(i))
        arc(points, AXLES[here], radius(here), n_in, n_out)
        n_in, here = n_out, i
    top = (AXLES[0][0] + to_sprocket[0] * R_SPROCKET, AXLES[0][1] + to_sprocket[1] * R_SPROCKET)
    last = points[-1]
    points.append(((last[0] + top[0]) / 2, (last[1] + top[1]) / 2 - SAG))
    points.append(points[0])
    return points


def links():
    """[(x, z, dir_x, dir_z)] per link and the pitch."""
    points = build_loop()
    at = [0.0]
    for a, b in zip(points, points[1:]):
        at.append(at[-1] + math.dist(a, b))
    pitch = at[-1] / LINKS

    def joint(s):
        s %= at[-1]
        i = max(k for k in range(len(at) - 1) if at[k] <= s)
        t = (s - at[i]) / max(1e-9, at[i + 1] - at[i])
        return tuple(points[i][k] + (points[i + 1][k] - points[i][k]) * t for k in (0, 1))

    out = []
    for i in range(LINKS):
        a, b = joint(i * pitch), joint((i + 1) * pitch)
        d = math.dist(a, b)
        out.append(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (b[0] - a[0]) / d, (b[1] - a[1]) / d))
    return out, pitch


if __name__ == "__main__":
    all_links, link_pitch = links()
    print("pitch %.2f loop %.1f lowest %.2f highest %.2f" % (
        link_pitch, link_pitch * LINKS, min(q[1] for q in all_links), max(q[1] for q in all_links)))
