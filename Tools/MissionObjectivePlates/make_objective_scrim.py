"""Writes Scrim/T_ObjectiveScrim.png: the soft blob behind a plateless mission objective (design B, 2026-12-02).

64 x 64, white, alpha 1 in the middle 24 px and a smoothstep fade over the outer 20 px with round corners. UW_Mission
draws it as a 9-slice box (margin 0.5) tinted by UMissionObjectivePlateSettings::ScrimColor, so the fade keeps its width
however wide the title is. Import with build_objective_scrim.py.
Run: python make_objective_scrim.py
"""
import os

import numpy as np
from PIL import Image

SIZE = 64
FEATHER = 20
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'Scrim', 'T_ObjectiveScrim.png')


def main():
    centre = np.arange(SIZE) + 0.5
    inner_lo, inner_hi = FEATHER, SIZE - FEATHER
    dist_axis = np.maximum(np.maximum(inner_lo - centre, centre - inner_hi), 0.0)
    dist = np.hypot(dist_axis[None, :], dist_axis[:, None])
    t = np.clip(1.0 - dist / FEATHER, 0.0, 1.0)
    alpha = t * t * (3.0 - 2.0 * t)
    rgba = np.zeros((SIZE, SIZE, 4), np.uint8)
    rgba[..., :3] = 255
    rgba[..., 3] = np.round(alpha * 255).astype(np.uint8)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    Image.fromarray(rgba, 'RGBA').save(OUT)
    print(OUT)


if __name__ == '__main__':
    main()
