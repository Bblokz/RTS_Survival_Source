"""Simulates the Polish flag in the wind (24 s loop, 20 frames a second).   python flag_sim.py
-> Saved/Warsaw/poles/vat/Flag.npz (frames in metres, triangles, uv). The solver is the one of the Paris living set (read only)."""
import math
import os
import sys

import numpy as np

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2")
import vat  # noqa: E402

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/poles/vat/"
LOOP = 24.0
WIDTH, HEIGHT, ROWS, COLS = 3.6, 2.25, 9, 16          # 5:8, hoisted at x = 0, top edge at z = 0


def main():
    os.makedirs(OUT, exist_ok=True)
    x, e, t, at = vat.grid(ROWS, COLS, lambda r, c: (c * WIDTH * 0.96, 0.10 * math.sin(7 * c) * c, -r * HEIGHT), (HEIGHT, WIDTH), bend=0.04)
    pins = [at(r, 0) for r in range(ROWS + 1)]
    body = vat.Body(x, e, t, mass=0.17 * WIDTH * HEIGHT / len(x) * 1.4, pinned=pins)
    kicks = ((3.2, 3.5), (8.8, -3.0), (13.6, 4.0), (19.9, 3.0))
    wind = vat.Wind(LOOP, (0.95, 0.28, 0.12), 6.2, ((1, 0.9, 0.4), (3, 1.1, 1.1), (7, 0.7, 2.0)), eddy=1.8, seed=21, kicks=kicks, kick_width=0.9)
    f, _ = vat.run(body, wind, LOOP, damp=0.9)
    uv = np.array([(c / COLS, r / ROWS) for r in range(ROWS + 1) for c in range(COLS + 1)])
    np.savez_compressed(OUT + "Flag.npz", frames=f.astype("f4"), tris=np.asarray(t), uv=uv)
    print("Flag verts", f.shape[1], "seam", round(float(np.abs(f[0] - f[-1]).max()), 3), "box", np.round(f.min((0, 1)), 2), np.round(f.max((0, 1)), 2),
          "mean end", np.round(f[:, at(ROWS // 2, COLS)].mean(0), 2), "speed", round(float(np.abs(np.diff(f, axis=0)).max() * vat.FPS), 1))


if __name__ == "__main__":
    main()
