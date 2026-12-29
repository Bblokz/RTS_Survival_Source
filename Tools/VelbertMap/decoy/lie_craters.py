"""Where the painted craters lie (east, north in metres at full size, kind). Used by lie_kit (Blender) and by the pictures."""
import decoy_layout as DL

CRATERS = [(-22, 36, 1), (30, 41, 2), (58, -24, 1), (-60, -20, 2), (14, -44, 1), (-34, -36, 2), (44, 32, 1)]


def at(lie):
    return [(x * DL.S[lie], y * DL.S[lie]) for x, y, _ in CRATERS]
