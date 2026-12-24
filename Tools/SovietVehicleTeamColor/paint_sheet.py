"""paint_sheet.py <folder> <out.jpg> [regex] [columns] [case,case]: pictures of ue_paint_test.py side by side."""
import json, re, sys
import cv2, numpy as np
D, O = sys.argv[1].rstrip("/") + "/", sys.argv[2]; X = sys.argv[3] if len(sys.argv) > 3 else "."; N = int(sys.argv[4]) if len(sys.argv) > 4 else 6; C = (sys.argv[5] if len(sys.argv) > 5 else "old,blue").split(",")
t = []
for n in sorted(json.load(open(D + "index.json"))):
    if not re.search(X, n): continue
    r = np.hstack([cv2.resize(cv2.imread(D + n + "." + c + ".png"), (256, 256), interpolation=cv2.INTER_AREA) for c in C]); cv2.putText(r, n[:46], (4, 13), 0, .4, (255, 255, 255), 1); t.append(r)
while len(t) % N: t.append(np.zeros_like(t[0]))
cv2.imwrite(O, np.vstack([np.hstack(t[k:k + N]) for k in range(0, len(t), N)]), [cv2.IMWRITE_JPEG_QUALITY, 88])
