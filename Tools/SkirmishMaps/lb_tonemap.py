"""Tonemap SK_Leitungsbruch EXR captures with ONE shared exposure per folder (or per --key image) so shader
brightness differences survive (dfs_tonemap exposes each shot on its own). ACES (Narkowicz) + sRGB.

    python lb_tonemap.py <folder> [--ev -0.5] [--key <exr name to meter on>] [--prefix rts_] [--k 15.97]
"""
import os
import sys

os.environ.setdefault("OPENCV_IO_ENABLE_OPENEXR", "1")
import cv2  # noqa: E402
import numpy as np  # noqa: E402


def load(path):
    return cv2.imread(path, cv2.IMREAD_UNCHANGED)[..., :3][..., ::-1].astype(np.float32)


def meter(a):
    lum = a @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    lo, hi = np.percentile(lum, [5, 98])
    sel = lum[(lum >= lo) & (lum <= hi)]
    return float(np.exp(np.log(np.maximum(sel, 1e-6)).mean()))


def write(a, k, out):
    x = a * k
    y = np.clip((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0)
    srgb = np.where(y <= 0.0031308, 12.92 * y, 1.055 * np.power(y, 1 / 2.4) - 0.055)
    cv2.imwrite(out, (srgb[..., ::-1] * 255.0 + 0.5).astype(np.uint8))


def main(argv):
    folder = argv[0].rstrip("/\\") + "/"
    ev = float(argv[argv.index("--ev") + 1]) if "--ev" in argv else -0.5
    prefix = argv[argv.index("--prefix") + 1] if "--prefix" in argv else ""
    names = sorted(f for f in os.listdir(folder) if f.endswith(".exr") and f.startswith(prefix))
    if "--key" in argv:
        geo = meter(load(folder + argv[argv.index("--key") + 1]))
    else:
        geo = float(np.exp(np.mean([np.log(meter(load(folder + n))) for n in names])))
    k = 0.18 / geo * 2.0 ** ev
    if "--k" in argv:                         # fixed exposure across rounds (r2 metered 15.97 at --ev 1.0)
        k = float(argv[argv.index("--k") + 1])
    for n in names:
        write(load(folder + n), k, folder + n[:-4] + ".png")
    print("shared exposure k=%.4f (geo %.5f) over %d shots" % (k, geo, len(names)))


if __name__ == "__main__":
    main(sys.argv[1:])
