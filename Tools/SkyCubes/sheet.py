"""Builds comparison sheets from the test renders: python sheet.py <outdir> <N> name1 name2 ..."""
import sys, os
import cv2
import numpy as np

out, n, names = sys.argv[1], sys.argv[2], sys.argv[3:]
rows = []
for nm in names:
    a = cv2.imread(os.path.join(out, '%s_%s_longlat.png' % (nm, n)))
    a = cv2.resize(a[:int(a.shape[0] * 0.6)], (960, 288), interpolation=cv2.INTER_AREA)
    b = cv2.resize(cv2.imread(os.path.join(out, '%s_crop0.png' % nm)), (412, 288), interpolation=cv2.INTER_AREA)
    r = np.hstack([a, b])
    cv2.putText(r, nm, (8, 24), cv2.FONT_HERSHEY_SIMPLEX, 0.7, (0, 0, 0), 4)
    cv2.putText(r, nm, (8, 24), cv2.FONT_HERSHEY_SIMPLEX, 0.7, (255, 255, 255), 2)
    rows.append(r)
for i in range(0, len(rows), 3):
    cv2.imwrite(os.path.join(out, 'sheet_%d.png' % (i // 3)), np.vstack(rows[i:i + 3]))
