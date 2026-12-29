"""Brightness (0-255) of the light in the cracks: cracks_measure.py <run folder> <look> ...
A lit crack = pink pixels (red at least as strong as blue, hardly any green) in the band of the three tanks; the cover = the median of the other violet pixels within 60 pixels of them."""
import sys
import numpy as np
from PIL import Image, ImageFilter
for look in sys.argv[2:]:
    for s in ("before", "025", "050", "100", "150", "340", "370", "410"):
        a = np.asarray(Image.open("%s/%s_%s.png" % (sys.argv[1], look, s)).convert("RGB")).astype(float)[330:780, 460:1460]
        r, g, b = a[..., 0], a[..., 1], a[..., 2]; y = a @ [.2126, .7152, .0722]
        m = (r > 45) & (r >= .95 * b) & (b > .45 * r) & (g < .62 * r)
        m &= y > 1.25 * np.asarray(Image.fromarray(y.astype(np.uint8)).filter(ImageFilter.BoxBlur(9)))          # thin and brighter than round about: no smoke
        near = np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.BoxBlur(60))) > 1
        c = near & ~m & (b > 1.15 * r) & (g < .8 * r)
        print(look, s, "lit %5d pixels" % m.sum(), ("crack %.0f (top %.0f) cover %.1f ratio %.1f" % (y[m].mean(), np.percentile(y[m], 95), np.median(y[c]), y[m].mean() / np.median(y[c]))) if m.sum() > 40 and c.any() else "")
