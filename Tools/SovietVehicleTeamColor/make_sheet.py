"""make_sheet.py <out.jpg> <view> <columns> <regex> [size]: contact sheet of cap/rest. Views: RtsCamera, FrontRight, Front, Right."""
import glob, os, re, sys
import cv2, numpy as np
W = "D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/cap/rest/"; O, V, N, X = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]; Z = int(sys.argv[5]) if len(sys.argv) > 5 else 480
t = []
for f in sorted(glob.glob(W + "*/*_%s_idle.png" % V)):
    n = os.path.basename(os.path.dirname(f))
    if not re.search(X, n): continue
    i = cv2.imread(f); h, w = i.shape[:2]; k = int(min(h, w) * .8); y, x = (h - k) // 2, (w - k) // 2; i = cv2.resize(i[y:y + k, x:x + k], (Z, Z), interpolation=cv2.INTER_AREA)
    cv2.putText(i, n, (8, 20), 0, .55, (0, 0, 0), 3); cv2.putText(i, n, (8, 20), 0, .55, (255, 255, 255), 1); t.append(i)
while len(t) % N: t.append(np.zeros_like(t[0]))
cv2.imwrite(O, np.vstack([np.hstack(t[k:k + N]) for k in range(0, len(t), N)]), [cv2.IMWRITE_JPEG_QUALITY, 88]); print(len(t))
