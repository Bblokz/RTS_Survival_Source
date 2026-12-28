"""Heights and paint of UT_RunningGear: hills and small craters on one part, flat ground on the other. Plain Python + numpy."""
import json
import numpy as np

OUT = "D:/UE5Projects/RTS_Survival/Saved/RunningGear/map/"
COMPONENTS, QUADS, QUAD_CM = 12, 127, 50.0
Z_UNIT = 100.0 / 128.0                          # centimetres per height step at actor scale Z 100
FLAT_FROM_Y = 17000.0                           # the ground is level from here to the edge
N = COMPONENTS * QUADS + 1
HALF = (N - 1) * QUAD_CM / 2


def main():
    import os
    os.makedirs(OUT, exist_ok=True)
    rng = np.random.default_rng(20261226)
    axis = np.arange(N) * QUAD_CM - HALF
    x, y = np.meshgrid(axis, axis)              # row = y, column = x
    z = np.zeros_like(x)
    # Hills: broad round tops 2 to 7 m high.
    for _ in range(46):
        cx, cy = rng.uniform(-HALF, HALF), rng.uniform(-HALF, 12000)
        radius, height = rng.uniform(3000, 7000), rng.uniform(200, 700)
        height = min(height, radius * 0.115)
        z += height * np.exp(-((x - cx) ** 2 + (y - cy) ** 2) / (2 * (radius * 0.5) ** 2))
    # Rolling ground: long shallow waves, so no lane is level.
    z += 22 * np.sin(x / 870 + 0.4) * np.sin(y / 1030) + 9 * np.sin(x / 310 + y / 520)
    # Craters 2 to 5 m wide with a low rim.
    craters, mask = [], np.zeros_like(x)
    while len(craters) < 900:
        cx, cy = rng.uniform(-HALF + 2000, HALF - 2000), rng.uniform(-HALF + 2000, 14500)
        radius = rng.uniform(100, 250)
        if any((cx - a) ** 2 + (cy - b) ** 2 < (radius + c + 260) ** 2 for a, b, c in craters):
            continue
        craters.append((cx, cy, radius))
        depth, reach = radius * rng.uniform(0.18, 0.27), radius * 1.7
        i0, i1 = np.searchsorted(axis, (cx - reach, cx + reach))
        j0, j1 = np.searchsorted(axis, (cy - reach, cy + reach))
        r = np.hypot(x[j0:j1, i0:i1] - cx, y[j0:j1, i0:i1] - cy) / radius
        bowl = np.where(r < 1, -depth * (1 - r ** 2), 0) + depth * 0.28 * np.exp(-((r - 1.12) / 0.24) ** 2)
        z[j0:j1, i0:i1] += bowl
        mask[j0:j1, i0:i1] = np.maximum(mask[j0:j1, i0:i1], np.clip(1.5 - r, 0, 1))
    blend = np.clip((FLAT_FROM_Y - y) / 2500.0, 0, 1)
    z *= blend * blend * (3 - 2 * blend)
    height = np.clip(np.round(z / Z_UNIT) + 32768, 0, 65535).astype("<u2")
    height.tofile(OUT + "height.r16")
    gravel = np.clip(mask * 230, 0, 255).astype(np.uint8)
    (255 - gravel).tofile(OUT + "sand.r8")
    gravel.tofile(OUT + "gravel.r8")
    slope = np.degrees(np.arctan(np.hypot(*np.gradient(z, QUAD_CM))))
    hills = slope[y < 14500]
    info = {"n": N, "half": HALF, "z_min": float(z.min()), "z_max": float(z.max()), "craters": len(craters),
            "slope_p50": float(np.percentile(hills, 50)), "slope_p99": float(np.percentile(hills, 99)), "slope_max": float(hills.max())}
    json.dump(info, open(OUT + "info.json", "w"))
    print(info)


main()
