"""The critic's measures (V:/RR_Velbert/critic_r2/fin.py) on pictures: brightness, red minus blue, amber share, share of the contrast in fine and in large forms.   python ground_measure.py <picture>..."""
import sys, os
import numpy as np
from PIL import Image
from scipy import ndimage as nd


def numbers(a):
    L = a @ [.2126, .7152, .0722]
    m = nd.uniform_filter(L, 9); sd = np.sqrt(np.maximum(nd.uniform_filter(L * L, 9) - m * m, 0))
    g = sd > 1.2; g = nd.binary_erosion(nd.binary_opening(g, iterations=2), iterations=2)
    l, c = L[g], a[g]; d = c[:, 0] - c[:, 2]
    s1, s2 = nd.gaussian_filter(L, 4), nd.gaussian_filter(L, 32)
    v = [np.var((L - s1)[g]), np.var((s1 - s2)[g]), np.var(s2[g])]; t = sum(v)
    return "ground %3.0f std %4.1f  R-B %5.1f  blue %3.0f %% amber %3.0f %%  fine %3.0f mid %3.0f large %3.0f" % (l.mean(), l.std(), d.mean(), 100 * (d < -8).mean(), 100 * (d > 8).mean(), *[100 * x / t for x in v])


if __name__ == "__main__":
    for f in sys.argv[1:]:
        print("%-22s %s" % (os.path.basename(f)[:-4], numbers(np.asarray(Image.open(f).convert("RGB"), float))))
