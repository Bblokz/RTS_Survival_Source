"""movers.json (from the editor) -> moves.json {label: dz cm}: props follow the landscape change; inside the road
footprint they stand on the road surface (5 cm above the new landscape). Only actors that stood on the ground."""
import json
import sys

import numpy as np

import rd_common as C

TAG = sys.argv[1] if len(sys.argv) > 1 else "Ger"
P = C.SAVED / ("plan_%s" % TAG)
H = C.load_height(TAG)
raw = np.fromfile(P / "new_height.r16", dtype="<u2").reshape(C.N, C.N)
Hn = (raw.astype(float) - 32768.0) * 100.0 / 128.0
inside = np.load(P / "inside.npy")
moves = {}
for lab, x, y, z in json.load(open(P / "movers.json")):
    old = float(C.bilinear(H, x, y))
    if abs(z - old) > 60.0:
        continue
    new = float(C.bilinear(Hn, x, y))
    i, j = int(round((x - C.ORIGIN) / 100)), int(round((y - C.ORIGIN) / 100))
    if inside[j, i]:
        new += 5.0
    if abs(new - old) > 2.0:
        moves[lab] = round(new - old, 1)
json.dump(moves, open(P / "moves.json", "w"))
print("moves", len(moves), "max", max([abs(v) for v in moves.values()] or [0]))
