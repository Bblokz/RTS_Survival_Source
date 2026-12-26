"""Contact sheets of the simulations: python sims_view.py [name ...] -> Saved/Paris/living2/sims/<name>.jpg (8 times, game camera angle)."""
import glob, os, sys
import numpy as np
from PIL import Image, ImageDraw
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/sims/"
A = np.asarray(Image.open("D:/UE5Projects/RTS_Survival/Saved/Paris/living2/textures/T_ParisLiving2_Atlas.png")).astype(float)
CELLS = ["qbanner", "velvet", "zinc", "silk", "tarp", "plastic", "news", "poster", "dial", "millred", "brick", "sticks", "steel", "rust", "wood", "swatch"]
for name in sys.argv[1:] or [os.path.basename(p)[:-4] for p in glob.glob(OUT + "*.npz")]:
    d = np.load(OUT + name + ".npz"); f, t, uv = d["frames"], d["tris"], d["uv"]; k = CELLS.index(str(d["cell"])); y0, x0 = divmod(k, 4)
    az, el = np.radians(25), np.radians(38)                                 # camera looks along -X from above
    fw = -np.array([np.cos(el) * np.cos(az), np.cos(el) * np.sin(az), np.sin(el)]); rt = np.cross(fw, [0, 0, 1]); rt /= np.linalg.norm(rt); up = np.cross(rt, fw)
    P = np.stack([f @ rt, f @ up, f @ fw], -1); lo, hi = P.min((0, 1)), P.max((0, 1)); s = 330 / max(hi[0] - lo[0], hi[1] - lo[1])
    sheet = Image.new("RGB", (1400, 700), (70, 68, 64)); dr = ImageDraw.Draw(sheet)
    for i in range(8):
        q = P[int(i * len(f) / 8)]; w = f[int(i * len(f) / 8)]; ox, oy = (i % 4) * 350 + 10, (i // 4) * 350 + 340
        S = np.stack([ox + (q[:, 0] - lo[0]) * s, oy - (q[:, 1] - lo[1]) * s], -1)
        if len(t) == 0: dr.line([tuple(p) for p in S], fill=(20, 20, 20), width=3); continue
        for tri in t[np.argsort(-q[t][:, :, 2].mean(1))]:
            n = np.cross(w[tri[1]] - w[tri[0]], w[tri[2]] - w[tri[0]]); n /= np.linalg.norm(n) + 1e-9
            c = uv[tri].mean(0); px = A[int((y0 + np.clip(c[1], 0, .99)) * 512), int((x0 + np.clip(c[0], 0, .99)) * 512)]
            if px[3] < 90: continue
            dr.polygon([tuple(p) for p in S[tri]], fill=tuple(int(v) for v in np.clip(px[:3] * (0.45 + 0.75 * abs(n @ np.array([.5, .3, .81]))), 0, 255)))
        dr.text((ox, (i // 4) * 350 + 4), "%s %.1f s" % (name, i * 3), fill=(255, 255, 255))
    sheet.save(OUT + name + ".jpg", quality=88)
