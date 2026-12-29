"""Where a point of the map lies in a picture of game_look.py (1600 x 900, 90 degrees, 58 degrees down, looking north)."""
import math

import numpy as np

HIGH = np.load("V:/RR_Velbert/terrain/gen/height.npy")


def ground(x, y):
    return float(HIGH[int(min(max((50400 - x) // 100, 0), 1008)), int(min(max((y + 50400) // 100, 0), 1008))])


def pixel(cx, cy, arm, x, y, up=50.0, reach=150.0):
    c, s = math.cos(math.radians(58)), math.sin(math.radians(58))
    dx, dy, dz = x - (cx - arm * c), y - cy, ground(x, y) + up - (max(ground(cx, cy), 0) + 100 + arm * s)
    d = dx * c - dz * s
    if d < 100:
        return None
    u, v = 800 + 800 * dy / d, 450 - 800 * (dx * s + dz * c) / d
    return (int(u), int(v), 800 * reach / d) if 0 < u < 1600 and 0 < v < 900 else None
