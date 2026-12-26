"""Numpy twin of lrv_motion.HLSL: where does every vertex go at a second of the loop? Used for the Blender previews and by
    python lrv_pose.py      -> for every object: largest travel, and the largest step over the loop seam against a normal step."""
import json
import math

import numpy as np

import lrv_motion as M


def smooth(a, b, x):
    q = np.clip((x - a) / (b - a), 0, 1)
    return q * q * (3 - 2 * q)


def frac(x):
    return x - np.floor(x)


def turned(r, ax, a):
    ca, sa = np.cos(a)[:, None], np.sin(a)[:, None]
    return r * ca + np.cross(ax, r) * sa + ax * ((ax * r).sum(1)[:, None] * (1 - ca)) - r


def offsets(L, D, seconds):
    """L (n, 3) Unreal local cm; D (n, 10) the five motion UV pairs as Blender holds them (V not yet flipped)."""
    ty, w = np.round(D[:, 0]).astype(int), D[:, 1]
    piv, amt = np.stack([D[:, 2], D[:, 3], D[:, 4]], 1), D[:, 5]
    n, ph = D[:, 6], D[:, 7]
    yaw, pit = np.radians(D[:, 8]), np.radians(D[:, 9])
    ax = np.stack([np.cos(pit) * np.cos(yaw), np.cos(pit) * np.sin(yaw), np.sin(pit)], 1)
    t = seconds % M.LOOP
    u = t * 2 * math.pi / M.LOOP
    r, out = L - piv, np.zeros_like(L)
    k = L @ np.array((0.011, 0.017, 0.013))
    gust = 0.6 + 0.4 * np.sin(2 * u + ph) * np.sin(3 * u + 1.7 * ph)
    s = 0.5 + 0.5 * (0.62 * np.sin(n * u - k + ph) + 0.38 * np.sin((2 * n + 3) * u - 1.9 * k + 2 * ph))
    m = ty == M.CLOTH; out[m] = (ax * (w * amt * s * gust)[:, None])[m]
    s = 0.7 * np.sin(n * u - 6 * w + ph) + 0.3 * np.sin((2 * n + 1) * u - 11 * w + 2 * ph)
    m = ty == M.FLAG; out[m] = (ax * (w * amt * s * (0.72 + 0.28 * np.sin(2 * u + ph)))[:, None])[m]
    c = frac(n * t / M.LOOP + ph)
    up = np.where(c < M.POP, smooth(0, M.POP, c) ** 0.6 * (1 + 0.05 * np.sin(c * 42)), np.clip(1 - (c - M.POP) / 0.02, 0, 1))
    m = ty == M.BUBBLE; out[m] = (r * (up - 1)[:, None])[m]
    p = frac(c - M.POP) / 0.6
    ring = np.stack([r[:, 0] * (0.12 + 0.88 * np.sqrt(p) - 1), r[:, 1] * (0.12 + 0.88 * np.sqrt(p) - 1), r[:, 2] * ((1 - p) * np.clip(p * 14, 0, 1) - 1)], 1)
    m = ty == M.RING; out[m] = np.where((p >= 1)[:, None], -r, ring)[m]
    q = c - M.POP
    h = np.where(q < 0, smooth(0.06, M.POP, c), (1 - smooth(0, 0.03, q)) - 0.30 * np.sin(q * 62) * np.exp(-13 * np.maximum(q, 0)) * smooth(0, 0.03, q))
    m = ty == M.BOB; out[m] = (turned(r, ax, np.radians(amt) * h * w) + np.stack([0 * h, 0 * h, amt * 1.6 * h * w], 1))[m]
    m = ty == M.CONVEY; out[m] = (ax * (amt * c)[:, None])[m]
    s = np.clip(c * 9, 0, 1) * np.clip((1 - c) * 5, 0, 1)
    fall = ax * (amt * c * 0.10)[:, None] + np.stack([0 * c, 0 * c, -amt * c * c], 1) + r * (s - 1)[:, None]
    m = ty == M.FALL; out[m] = fall[m]
    side = (np.sin(c * 9 + 40 * ph) * 0.12 + (frac(ph * 7.3) - 0.5) * 0.6) * c * amt
    a2 = c * 14 + 30 * ph
    spun = np.stack([r[:, 0] * np.cos(a2) - r[:, 2] * np.sin(a2), r[:, 1], r[:, 0] * np.sin(a2) + r[:, 2] * np.cos(a2)], 1)
    lift = 0.13 * np.sin(c * 3.4) - w * c * c + 0.02 * np.sin(c * 21 + 60 * ph)
    drift = np.stack([ax[:, 0] * amt * c - ax[:, 1] * side, ax[:, 1] * amt * c + ax[:, 0] * side, amt * lift], 1) + spun * s[:, None] - r
    m = ty == M.DRIFT; out[m] = drift[m]
    a = np.zeros(len(L))
    m = ty == M.SWING; a[m] = (np.radians(amt) * w * (0.65 + 0.35 * np.sin(2 * u + ph)) * (0.75 * np.sin(n * u + ph) + 0.25 * np.sin((n + 3) * u + 1.7 * ph)))[m]
    m = ty == M.SPIN; a[m] = (n * u + 0.2 * np.sin(n * u) + ph)[m]
    v = float(M.arm(np, np.array([t]))[0])
    hits = [t - h for h in M.ARM_HITS if t > h]
    hit = hits[-1] if hits else 99.0
    v += 0.10 * abs(math.sin(hit * 11)) * math.exp(-3.2 * hit) + 0.012 * math.sin(37 * u) * v
    m = ty == M.ARM; a[m] = (np.radians(amt) * w * v)[m]
    g = 0.5 + 0.5 * np.sin(n * u + ph)
    m = ty == M.GUST; a[m] = (np.radians(amt) * w * (g * g * (0.85 + 0.15 * np.sin((3 * n + 5) * u)) - 0.3 + 0.10 * np.sin((2 * n + 7) * u + ph) * g))[m]
    q = c - M.SHUT_AT
    top = 1 + 0.05 * math.sin(23.56) * 0.62
    o = np.where(q < 0, smooth(0, M.SHUT_AT, c) + 0.05 * np.sin(c * 38) * c,
                 np.where(q < M.SHUT_TIME, top * (1 - (q / M.SHUT_TIME) ** 2), 0.09 * np.abs(np.sin((q - M.SHUT_TIME) * M.BOUNCE)) * np.exp(-22 * np.maximum(q - M.SHUT_TIME, 0))))
    m = ty == M.SLAM; a[m] = (np.radians(amt) * w * o)[m]
    m = np.isin(ty, (M.SWING, M.SPIN, M.ARM, M.GUST, M.SLAM)); out[m] = turned(r, ax, a)[m]
    return out


def main():
    import glob
    import os
    names = {v: k for k, v in vars(M).items() if k.isupper() and isinstance(v, int) and v in range(14) and k not in ("PHASE_SLOT",)}
    dt = 1 / 60
    rows = {}
    for path in sorted(glob.glob("D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/test/mesh_*.npz")):
        z = np.load(path)
        L, D = z["co"] * (1, -1, 1), z["data"]
        bad = int((~np.isfinite(D)).sum() + ((D[:, 0] < -0.01) | (D[:, 0] > 13.01) | (abs(D[:, 0] - np.round(D[:, 0])) > 1e-3)).sum())
        ty = np.round(D[:, 0]).astype(int)
        whole = D[np.isin(ty, (M.SWING, M.SPIN, M.GUST, M.SLAM, M.CLOTH, M.FLAG, M.BUBBLE, M.RING, M.BOB, M.CONVEY, M.FALL, M.DRIFT)), 6]
        frames = np.stack([L + offsets(L, D, t) for t in np.arange(0, M.LOOP, 0.1)])
        steps = [np.linalg.norm(offsets(L, D, t + dt) - offsets(L, D, t), axis=1).max() for t in np.arange(0, M.LOOP - dt, 0.05)]
        seam = np.linalg.norm(offsets(L, D, 0.0) - offsets(L, D, M.LOOP - dt), axis=1)
        travel = np.linalg.norm(frames - L, axis=2).max(0)
        # recycled parts (chaff, grain, cleats) jump back to their start: how large is a triangle on screen while it jumps?
        T, jump = z["tris"], 0.0
        for t in np.arange(0, M.LOOP, dt) if np.isin(ty, (M.DRIFT, M.FALL)).any() else ():
            p0, p1 = L + offsets(L, D, t), L + offsets(L, D, t + dt)
            far = np.isin(ty[T[:, 0]], (M.DRIFT, M.FALL)) & (np.linalg.norm(p1[T] - p0[T], axis=2).max(1) > 60)
            for q in (p0, p1):
                if far.any():
                    v = q[T[far]]
                    jump = max(jump, float(np.linalg.norm(v[:, 1] - v[:, 0], axis=1).max()), float(np.linalg.norm(v[:, 2] - v[:, 0], axis=1).max()))
        lo, hi = frames.min((0, 1)), frames.max((0, 1))
        grow_neg, grow_pos = np.maximum(L.min(0) - lo, 0), np.maximum(hi - L.max(0), 0)
        rest = max(grow_neg.max(), grow_pos.max())
        name = os.path.basename(path)[5:-4].replace("SM_WAR_LRV_", "")
        rows[name] = dict(size_while_jumping_cm=round(jump, 2), bad_values=bad, cycles_whole=bool(np.allclose(whole, np.round(whole), atol=1e-3)), moving_share=round(float((travel > 1).mean()), 2),
                          travel_cm=round(float(travel.max()), 1), seam_step_cm=round(float(seam.max()), 2), largest_step_cm=round(float(max(steps)), 2),
                          median_step_cm=round(float(np.median(steps)), 2), bounds_growth_cm=round(float(rest), 1), grow_neg=[math.ceil(v) + 5 for v in grow_neg], grow_pos=[math.ceil(v) + 5 for v in grow_pos],
                          motions=[names.get(int(k), str(k)) for k in np.unique(ty)])
        print(name, json.dumps(rows[name]))
    with open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/test/motion_report.json", "w") as f:
        json.dump(rows, f, indent=1)


if __name__ == "__main__":
    main()
