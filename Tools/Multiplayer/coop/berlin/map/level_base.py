"""Levels the ground of the Soviet refinery pad, which may not slope more than five degrees. Run after clear_base.py."""
import math

PAD = (8200.0, -33400.0, 13600.0, -28900.0)
BLEND = 700.0
LAND = "D:/UE5Projects/RTS_Survival/Source/Tools/Multiplayer/coop/berlin/map/land.py"

source = open(LAND, encoding="utf-8").read().rstrip()
assert source.endswith("run()")
exec(compile(source[:-len("run()")], LAND, "exec"), globals())


def level():
    land = Land()
    step = land.scale.x
    x0, y0 = [int(v) for v in land.grid(PAD[0] - BLEND, PAD[1] - BLEND)]
    x1, y1 = [int(v) + 1 for v in land.grid(PAD[2] + BLEND, PAD[3] + BLEND)]
    inner = [land.h[y * land.wide + x] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
    flat = sorted(inner)[len(inner) // 2]
    worst = 0
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            wx = land.origin.x + (x + land.x0) * step
            wy = land.origin.y + (y + land.y0) * step
            away = math.hypot(max(PAD[0] - wx, 0, wx - PAD[2]), max(PAD[1] - wy, 0, wy - PAD[3]))
            if away >= BLEND:
                continue
            t = 1 - away / BLEND
            t = t * t * (3 - 2 * t)
            at = y * land.wide + x
            worst = max(worst, abs(land.h[at] - flat))
            land.h[at] = int(round(land.h[at] + (flat - land.h[at]) * t))
    print("level", (flat - 32768) / 128.0 * land.scale.z + land.origin.z, "largest change cm", worst / 128.0 * land.scale.z)
    land.write()


level()
