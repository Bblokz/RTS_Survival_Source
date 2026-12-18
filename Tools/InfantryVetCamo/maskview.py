"""Debug: render a spec's fabric mask (and keep/helmet masks) tinted on the stock texture.
Usage: python maskview.py <Suit> "<fabric expr>" [more exprs...]  -> Saved/InfantryVetCamo/previews/<Suit>_mask.jpg"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import camolib as lib
import pepelzvezda as pz
import infcamo
tw = lib.twcamo
name = sys.argv[1]
s = infcamo.spec(name)
part = [p for p in s["parts"] if not p.get("preview_only")][0]["part"]
c = tw.Canvas(part)
env = pz.texel_vars(c)
tints = [np.array([1.0, 0.1, 0.8]), np.array([0.1, 0.9, 1.0]), np.array([1.0, 0.9, 0.1])]
img = (c.atlas.copy())
for i, e in enumerate(sys.argv[2:]):
    m = pz.expr(c, e, env)
    print("%-60s %.3f of used texels" % (e[:60], m.mean()))
    img[c.ys[m], c.xs[m], :3] = img[c.ys[m], c.xs[m], :3] * 0.35 + tints[i] * 0.65
path = lib.WORK + "/previews/%s_masktex.png" % name
Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "RGBA").save(path)
r = tw.Renderer([part])
tex = [tw.load_texture(path)]
sheet = Image.new("RGB", (4 * 420, 420))
for j, (y, p) in enumerate([(70, -62), (-90, -8), (90, -8), (0, -8)]):
    sheet.paste(r.render(tex, yaw_deg=y, pitch_deg=p, size=420), (j * 420, 0))
sheet.save(lib.WORK + "/previews/%s_mask.jpg" % name, quality=85)
