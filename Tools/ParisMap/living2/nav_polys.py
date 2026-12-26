"""nav_polys.py <old.umap> <new.umap>: walkable ground of every changed navigation tile in both maps, drawn at 4 cm per pixel. Prints where walkable or blocked ground or its area class differs."""
import contextlib, io, struct, sys
import numpy as np
from PIL import Image, ImageDraw
D = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2/"; T, PX = 988.0, 247; ns = {}
with contextlib.redirect_stdout(io.StringIO()): exec(open(D + "nav_diff.py").read(), ns)


def raster(layers, key):
    """Area class + 1 per pixel, 0 = not walkable."""
    im = Image.new("L", (PX, PX), 0); d = ImageDraw.Draw(im); polys = 0
    for lo, hi, b in sorted(layers):
        _c, _s, npoly, nvert = struct.unpack_from("<4H", b, 0); v = np.frombuffer(b, "<f8", nvert * 3, 8).reshape(-1, 3); at = 8 + nvert * 24; polys += npoly
        for p in range(npoly):
            q = struct.unpack_from("<I6H6HHBB", b, at + 32 * p); n, area = q[14], q[15] & 63
            if not 3 <= n <= 6 or max(q[1:1 + n]) >= nvert: raise ValueError("tile not understood at %s" % (key,))
            d.polygon([((-v[i][0] - key[0]) / 4, (-v[i][2] - key[1]) / 4) for i in q[1:1 + n]], fill=area + 1)
    return np.asarray(im).astype(int), polys


if __name__ == "__main__":
    for i, (a, b) in enumerate(zip(ns["old"], ns["new"])):
        a, b = a[2], b[2]; rows = []; bad = 0
        for k in sorted(set(a) | set(b)):
            if sorted(a.get(k, [])) == sorted(b.get(k, [])): continue
            try: (x, m), (y, n) = raster(a.get(k, []), k), raster(b.get(k, []), k)
            except (ValueError, struct.error) as e: bad += 1; continue
            rows.append((int(((x > 0) != (y > 0)).sum()), int((x != y).sum()), k, m, n, (x > 0).mean(), (y > 0).mean()))
        rows.sort(reverse=True); px = 16 / 1e4
        print("mesh %d: changed tiles %d (not understood %d); walkable ground differs in %d of them, total %.2f m2" % (i + 1, len(rows), bad, sum(r[0] > 0 for r in rows), sum(r[0] for r in rows) * px))
        for r in rows[:6]: print("    (%d, %d) walkable differs %.2f m2, area class differs %.2f m2, polygons %d -> %d, walkable %.1f %% -> %.1f %%" % (r[2][0] + 494, r[2][1] + 494, r[0] * px, r[1] * px, r[3], r[4], 100 * r[5], 100 * r[6]))
