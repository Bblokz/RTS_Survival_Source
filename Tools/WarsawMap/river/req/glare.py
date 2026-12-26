"""How bright is the sludge?   python glare.py   (system Python, PIL)      Limit of the critic: 150 of 255.
Pictures of pics_job.py in Saved/Warsaw/river/final: a pixel is sludge when it changes as soon as BP_WAR_Sludge is hidden. Bright pixels inside that
mask are sludge, bright pixels next to it are props and ground."""
import glob
import os

import numpy as np
from PIL import Image
from scipy import ndimage as ndi

F = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/final/"
for p in sorted(glob.glob(F + "*__nosludge.png")):
    n = os.path.basename(p)[:-14]
    if not os.path.exists(F + n + ".png"):
        continue
    a, b = [np.asarray(Image.open(q).convert("RGB")).astype(float) for q in (F + n + ".png", p)]
    grey = a @ [.299, .587, .114]
    m = ndi.binary_opening(ndi.median_filter((abs(a - b).max(2) > 9).astype("u1"), 7) > 0, iterations=3)      # small things on the sludge drop out
    s, o = grey[m], grey[~m]
    if s.size < 2000:
        print("%-18s no sludge found" % n)
        continue
    print("%-18s sludge %4.1f %% of the picture: mean %3d  p99 %3d  max %3d  over 150: %.2f %%   | rest of the picture over 150: %.2f %%" % (n, m.mean() * 100, s.mean(), np.percentile(s, 99), s.max(), (s > 150).mean() * 100, (o > 150).mean() * 100))
