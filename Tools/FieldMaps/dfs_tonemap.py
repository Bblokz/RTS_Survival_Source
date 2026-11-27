"""Expose + tonemap the EXR look shots of Field_DesertFelsentor (dfs_shots.capture_hdr) into PNGs.

Editor scene captures get no eye adaptation, so the exposure is done here: geometric-mean auto exposure (key 0.18)
with Ger_FirstMission's -0.5 EV bias, ACES filmic (Narkowicz fit), sRGB. One exposure per shot, like a game camera.

    set OPENCV_IO_ENABLE_OPENEXR=1 & python Source/Tools/FieldMaps/dfs_tonemap.py [names...]
"""
import os
import sys

os.environ.setdefault("OPENCV_IO_ENABLE_OPENEXR", "1")
import cv2  # noqa: E402
import numpy as np  # noqa: E402

SHOTS = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/DesertFelsentor/shots/"
BIAS_EV = -0.5


def tonemap(path):
    a = cv2.imread(path, cv2.IMREAD_UNCHANGED)[..., :3][..., ::-1].astype(np.float32)
    lum = a @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    lo, hi = np.percentile(lum, [5, 98])
    sel = lum[(lum >= lo) & (lum <= hi)]
    geo = float(np.exp(np.log(np.maximum(sel, 1e-5)).mean()))
    k = 0.18 / geo * 2.0 ** BIAS_EV
    x = a * k
    y = np.clip((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0)
    srgb = np.where(y <= 0.0031308, 12.92 * y, 1.055 * np.power(y, 1 / 2.4) - 0.055)
    out = path[:-4] + ".png"
    cv2.imwrite(out, (srgb[..., ::-1] * 255.0 + 0.5).astype(np.uint8))
    return out, geo, k


if __name__ == "__main__":
    # args: [folder] -> every final_*.exr in it (default: shots/)
    folder = sys.argv[1] if len(sys.argv) > 1 else SHOTS
    folder = folder.rstrip("/\\") + "/"
    for n in sorted(f[:-4] for f in os.listdir(folder) if f.startswith("final_") and f.endswith(".exr")):
        print(tonemap(folder + n + ".exr"))
