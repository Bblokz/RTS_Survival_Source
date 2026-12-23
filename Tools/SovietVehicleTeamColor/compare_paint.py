"""compare_paint.py <folder>: without a chevron every look must be what the original material draws.
Two drawings of the same original (old, old2) can differ in a few edge pixels; that noise is measured and allowed."""
import json, sys
import cv2, numpy as np
A = sys.argv[1].rstrip("/") + "/"; I = json.load(open(A + "index.json")); bad, blank, missing = [], [], []; painted = noisy = 0
P = json.load(open("D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/placements.json")); pic = lambda n, c: cv2.imread(A + n + "." + c + ".png").astype(int)
for n in sorted(I):
    old = pic(n, "old"); noise = np.abs(old - pic(n, "old2")).max(-1); noisy += noise.max() > 0
    if (np.ptp(old.reshape(-1, 3), axis=0) < 4).all(): blank.append(n)
    for c, ref in (("none", old), ("color", old), ("holes", pic(n, "oldholes")), ("blue", old)):
        d = np.abs(pic(n, c) - ref).max(-1); px = int((d > 0).sum())
        if c == "blue" and I[n][0] in P:
            painted += px > 50
            if px <= 50: missing.append(n)
        elif px > max(6, 2 * int((noise > 0).sum())): bad.append("%s %s: %d pixels differ, worst %d" % (n, c, px, d.max()))
        elif px: print("edge pixels: %s %s %d (same material twice: %d)" % (n, c, px, (noise > 0).sum()))
print("%d looks, %d with a chevron, %d where two drawings of the original differ" % (len(I), painted, noisy)); print("blank pictures (prove nothing):", blank); print("a place but no visible chevron:", missing)
print("\n".join(bad[:60])); print("PASS" if not bad and not blank and not missing else "FAIL %d" % len(bad + missing + blank))
