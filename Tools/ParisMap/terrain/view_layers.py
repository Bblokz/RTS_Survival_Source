"""Plan picture of the ground layers in roughly their tones: python view_layers.py <gen folder> <out.png> [x0 x1 y0 y1]   (north up)"""
import sys
import numpy as np
from PIL import Image
W = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/"
TONE = {"BerlinRubble": (92, 74, 60), "BerlinAsh": (150, 147, 140), "BerlinScrub": (84, 74, 42), "BerlinCobble": (118, 117, 114), "BerlinGlass": (44, 43, 43), "BerlinMud": (66, 60, 54)}
im = 0.0
for k, tone in TONE.items():
    a = np.fromfile(W + sys.argv[1] + "/Coop_Paris_layer_" + k + ".raw", np.uint8)
    n = 883 if a.size % 883 == 0 else None
    im = im + a.reshape(-1, n).T[..., None] / 255.0 * np.array(tone, float)          # rows are X from south to north after the turn
x0, x1, y0, y1 = [float(v) for v in sys.argv[3:7]] if len(sys.argv) > 6 else (-44100, 44100, -44100, 44100)
r = lambda v: int((v + 44100) / 100)
im = im[r(x0):r(x1), r(y0):r(y1)][::-1]
s = max(1, int(1400 / max(im.shape[:2])))
Image.fromarray(im.clip(0, 255).astype("uint8")).resize((im.shape[1] * s, im.shape[0] * s), Image.NEAREST).save(sys.argv[2])
