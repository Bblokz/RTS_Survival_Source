"""nav_diff.py <old.umap> <new.umap> [placed2.json]: compares the navigation meshes tile by tile. The tile reference (it holds a change counter) is ignored.
Prints the tiles whose shape changed, their place, and the nearest actor of this set."""
import json, math, struct, sys
import numpy as np

T = 988.0


def meshes(path):
    d = open(path, "rb").read(); k = struct.pack("<dd", T, T); ks = []; at = 0
    while (at := d.find(k, at)) >= 0:
        if 0 <= struct.unpack_from("<i", d, at - 28)[0] < 200000: ks.append(at)
        at += 16
    out = []
    for n, s in enumerate(ks):
        want = struct.unpack_from("<i", d, s - 28)[0]; e = ks[n + 1] if n + 1 < len(ks) else len(d); hits = []
        for a in range(8):
            v = np.frombuffer(d, "<f8", (e - s - a) // 8, s + a)
            with np.errstate(all="ignore"): ok = (np.abs(v[3:-2] - v[:-5] - T) < 1e-3) & (np.abs(v[5:] - v[2:-3] - T) < 1e-3) & (np.abs(v[:-5]) < 1e6)
            hits += [s + a + 8 * int(i) for i in np.flatnonzero(ok)]
        hits = sorted(hits)[:want]; tiles = {}
        for i, h in enumerate(hits):
            b = struct.unpack_from("<6d", d, h); end = hits[i + 1] - 100 if i + 1 < len(hits) else h + 48      # 100: the next tile's reference, sizes and header
            key = (round(-b[0] - T), round(-b[2] - T)); tiles.setdefault(key, []).append((b[1], b[4], d[h + 48:end]))
        out.append((want, len(hits), tiles))
    return out


old, new = meshes(sys.argv[1]), meshes(sys.argv[2])
mine = [(p["label"], p["at"]) for p in json.load(open(sys.argv[3]))["placed"]] if len(sys.argv) > 3 else []
for n, ((wa, fa, a), (wb, fb, b)) in enumerate(zip(old, new)):
    changed = [k for k in sorted(set(a) | set(b)) if sorted(a.get(k, [])) != sorted(b.get(k, []))]
    print("mesh %d: tiles %d / %d (read %d / %d), columns %d, columns with another shape: %d" % (n + 1, wa, wb, fa, fb, len(set(a) | set(b)), len(changed)))
    for k in changed[:25]:
        c = (k[0] + T / 2, k[1] + T / 2); near = sorted((max(abs(p[0] - c[0]), abs(p[1] - c[1])), l) for l, p in mine)[:1]
        print("   tile centre (%d, %d), bytes %s -> %s, nearest of mine %s" % (*c, [len(t[2]) for t in a.get(k, [])], [len(t[2]) for t in b.get(k, [])], near))
