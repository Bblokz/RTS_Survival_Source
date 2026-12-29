"""colour.py <run folder> <names...>: mean colour and saturation of the cover in the light, and the share of near white pixels."""
import sys
import numpy as np
from PIL import Image
AREA = {"heart35": (1150, 120, 1900, 1000), "shade30": (1100, 420, 1900, 1070), "sun35": (150, 450, 700, 900), "wide60": (150, 380, 900, 700)}
for n in sys.argv[2:]:
    box = next((b for k, b in AREA.items() if n.endswith(k)), (0, 0, 1920, 1080))
    a = np.asarray(Image.open("%s/%s.png" % (sys.argv[1], n)).convert("RGB").crop(box)).astype(float)
    L = a.mean(2); lit = L > np.percentile(L, 60)
    m = a[lit].mean(0)
    print("%-16s mean %3d %3d %3d  lit part %3d %3d %3d sat %.2f  over 200: %.2f %%" % (n, *a.reshape(-1, 3).mean(0), *m, (m.max() - m.min()) / m.max(), (a.min(2) > 200).mean() * 100))
