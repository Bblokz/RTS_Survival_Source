"""How much does a creeping camera make the walls flicker? python shimmer.py <tag before> <tag after> <view> [x,y,w,h]
Each picture of the pan is shifted back onto the one before it (best whole pixel shift, then bilinear); what is left in the fine detail is flicker."""
import sys
import numpy as np
from PIL import Image
W = 'D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/look/pics/'
b, a, view = sys.argv[1:4]
box = tuple(map(int, sys.argv[4].split(','))) if len(sys.argv) > 4 else (0, 0, 1920, 1080)


def fine(p):
    g = np.asarray(Image.open(p).convert('L').crop((box[0], box[1], box[0] + box[2], box[1] + box[3])), 'f')
    k = np.ones(9) / 9
    m = np.apply_along_axis(lambda r: np.convolve(r, k, 'same'), 1, np.apply_along_axis(lambda r: np.convolve(r, k, 'same'), 0, g))
    return (g - m)[8:-8, 8:-8]


for tag, side in ((b, 'before'), (a, 'after')):
    ims = [fine(W + '%s/%s_pan%d_%s.png' % (tag, side, i, view)) for i in range(8)]
    rest = []
    for p, q in zip(ims, ims[1:]):
        T, C = 48, []
        for y in range(0, p.shape[0] - T, T):               # per block: the wall is not flat, near parts move further
            for x in range(16, p.shape[1] - T - 16, T):
                r = p[y:y + T, x:x + T]
                e = [np.square(r - q[y:y + T, x + s:x + s + T]).mean() for s in range(-10, 11)]
                i = int(np.argmin(e))
                f = 0.0
                if 0 < i < 20:
                    d = e[i - 1] - 2 * e[i] + e[i + 1]
                    f = 0.5 * (e[i - 1] - e[i + 1]) / d if d else 0.0
                    f = max(-0.5, min(0.5, f))
                s = i - 10 + int(np.floor(f))
                t = f - np.floor(f)
                w = (1 - t) * q[y:y + T, x + s:x + s + T] + t * q[y:y + T, x + s + 1:x + s + 1 + T]
                if r.std() > 2:
                    C.append((np.square(r - w).mean() ** 0.5, r.std()))
        c = np.array(C)
        rest.append((np.median(c[:, 0]), np.median(c[:, 0] / c[:, 1]), np.median(c[:, 1])))
    r = np.array(rest).mean(0)
    print('%-7s flicker %.2f grey steps, %.0f %% of the fine detail (detail %.1f)' % (side, r[0], 100 * r[1], r[2]))
