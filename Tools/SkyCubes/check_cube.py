"""Checks rendered sky cubes: python check_cube.py <dir> [<verify dir>]

Seams: for every face border, compares the step across the cube edge with the step between the two texel rows just
inside it. A ratio near 1 means the edge is as smooth as the interior. With a verify dir (long-lat .hdr files
exported back from Unreal by ue_import_skycubes.py) it also writes <name>_roundtrip.png: generator long-lat on top,
Unreal export below, and prints which yaw shift lines them up.
"""
import glob
import os
import sys

import cv2
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cubeio import face_dirs
from skycube import longlat_dirs, sample_cube, tonemap


def seam_ratio(faces):
    n = faces[0].shape[0]
    worst = 0.0
    for f in range(6):
        for (u0, u1, v0, v1), inner, inner2 in (
                ((-1, 0, 0, n), faces[f][:, 0], faces[f][:, 1]),
                ((n, n + 1, 0, n), faces[f][:, -1], faces[f][:, -2]),
                ((0, n, -1, 0), faces[f][0], faces[f][1]),
                ((0, n, n, n + 1), faces[f][-1], faces[f][-2])):
            across = sample_cube(faces, face_dirs(f, n, u0, u1, v0, v1)).reshape(-1, 3)
            step_edge = np.abs(across - inner).mean()
            step_in = np.abs(inner - inner2).mean()
            worst = max(worst, step_edge / max(step_in, 1e-9))
    return worst


def main():
    src = sys.argv[1]
    verify = sys.argv[2] if len(sys.argv) > 2 else None
    for path in sorted(glob.glob(os.path.join(src, '*_faces.npy'))):
        look = os.path.basename(path).split('_')[0]
        faces = list(np.load(path))
        line = '%-16s seam ratio %.2f  max %.2f  min %.5f' % (look, seam_ratio(faces), max(f.max() for f in faces), min(f.min() for f in faces))
        hdr = os.path.join(verify, 'RTS_%sCube_Tex.hdr' % look) if verify else None
        if hdr and os.path.exists(hdr):
            back = cv2.imread(hdr, cv2.IMREAD_UNCHANGED)[:, :, ::-1]
            h, w = 256, 512
            mine = sample_cube(faces, longlat_dirs(w, h))
            small = cv2.resize(back, (w, h), interpolation=cv2.INTER_AREA)
            errs = [np.abs(np.log1p(np.roll(small, s, axis=1)) - np.log1p(mine)).mean() for s in range(0, w, w // 8)]
            best = int(np.argmin(errs))
            line += '  | unreal %dx%d  best yaw shift %d deg  err %.4f (worst %.4f)' % (
                back.shape[1], back.shape[0], best * 45, errs[best], max(errs))
            ex = 0.26 / max(mine[:h // 2].mean(), 1e-6) * 0.35
            cv2.imwrite(os.path.join(verify, look + '_roundtrip.png'), np.vstack([tonemap(mine, ex), tonemap(small, ex)])[:, :, ::-1])
        print(line, flush=True)


main()
