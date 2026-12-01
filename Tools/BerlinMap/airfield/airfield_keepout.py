"""Keep-out of the Soviet air patrol field on Ger_Berlin (2026-12-01, airfield_build.py): the pad row strip and the
supply yard, plus a margin. The Berlin generators (berlin_dress_gen.py, detail/detail_gen.py) skip rubble, decals and
props that would land in it, so a re-run does not refill the cleared field. Plain python (no unreal import).
Keep these numbers in step with ROW_* / STRIP_* / DUMP_* in airfield_build.py."""
import math

ROW_ORIGIN = (-18482.3, 16132.7)
ROW_YAW = 115.3327
RECTS = [((-5100.0, 8100.0), (-1850.0, 1450.0)),      # strip along the pad row
         ((8000.0, 9700.0), (-1850.0, -250.0))]       # supply yard past pad 1
DEFAULT_MARGIN = 600.0


def in_airfield(x, y, margin=DEFAULT_MARGIN):
    r = math.radians(ROW_YAW)
    dx, dy = x - ROW_ORIGIN[0], y - ROW_ORIGIN[1]
    along = dx * math.cos(r) + dy * math.sin(r)
    across = -dx * math.sin(r) + dy * math.cos(r)
    return any(a0 - margin <= along <= a1 + margin and c0 - margin <= across <= c1 + margin
               for (a0, a1), (c0, c1) in RECTS)
