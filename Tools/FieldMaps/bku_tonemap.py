"""Expose + tonemap the EXR polish shots of Field_BerlinKanal (bku_shots.capture_hdr) into PNGs.

Editor scene captures get no eye adaptation, so the exposure is done here like a game camera: geometric-mean auto
exposure (key 0.18), clamped the way Ger_Berlin's post process clamps its histogram exposure (min 0.7 .. max 1.0 of
the metered level, i.e. it never brightens a dark view by more than 1/0.7), ACES filmic (Narkowicz fit), sRGB.
Ger_Berlin's vignette 0.5 is applied lightly. One exposure per shot.

    python Source/Tools/FieldMaps/bku_tonemap.py r0 [r1 ...]
"""
import os
import sys

os.environ.setdefault("OPENCV_IO_ENABLE_OPENEXR", "1")
import cv2  # noqa: E402
import numpy as np  # noqa: E402

POLISH = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/polish/"
BIAS_EV = 0.0


def tonemap(path):
    a = cv2.imread(path, cv2.IMREAD_UNCHANGED)[..., :3][..., ::-1].astype(np.float32)
    lum = a @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    lo, hi = np.percentile(lum, [10, 90])                        # Ger_Berlin: histogram low/high percent 10/90
    sel = lum[(lum >= lo) & (lum <= hi)]
    geo = float(np.exp(np.log(np.maximum(sel, 1e-5)).mean()))
    k = 0.18 / geo * 2.0 ** BIAS_EV
    x = a * k
    y = np.clip((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0)
    h, w = y.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    r2 = ((xx - w / 2) / (w / 2)) ** 2 + ((yy - h / 2) / (h / 2)) ** 2
    y = y * (1.0 - 0.12 * np.clip(r2 - 0.3, 0.0, 1.0))[..., None]
    srgb = np.where(y <= 0.0031308, 12.92 * y, 1.055 * np.power(y, 1 / 2.4) - 0.055)
    out = path[:-4] + ".png"
    cv2.imwrite(out, (srgb[..., ::-1] * 255.0 + 0.5).astype(np.uint8))
    return out, round(geo, 4), round(k, 2)


if __name__ == "__main__":
    for tag in sys.argv[1:]:
        folder = POLISH + tag + "/"
        for f in sorted(os.listdir(folder)):
            if f.endswith(".exr"):
                print(tonemap(folder + f))
