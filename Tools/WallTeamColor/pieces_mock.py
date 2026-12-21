"""pieces_mock.py [max_nz]: stripe D on every Soviet wall piece, both faces, RTS camera -> mock/pieces_D.jpg"""
import sys

import numpy as np
from PIL import Image, ImageDraw

import stripe_mock as sm
import wallrender as wr

MAX_NZ = float(sys.argv[1]) if len(sys.argv) > 1 else 0.9
PIECES = ["SM_RustedRefinery_WalkableWall", "SM_RustedRefinery_WalkableWallHalf", "SM_RustedRefinery_WalkableWallQuarter",
          "SM_RustedRefinery_WalkableWallConnection_Left", "SM_RustedRefinery_WalkableWallConnection_Right",
          "SM_RustedRefinery_WalkableWallInnerCorner", "SM_RustedRefinery_WalkableGate"]
lo, hi, pin, pin_rgb = sm.VARIANTS["D 1.8-2.3 m (higher), dark pins"]
team = sm.TEAM["Blue"]


def shade(rgb, pos, n):
    if abs(n[2]) > MAX_NZ:
        return rgb
    z = pos[:, 2]
    lum = rgb @ sm.LUMA
    grime = np.clip(0.55 + 1.3 * (lum - 0.22), 0.45, 1.1)[:, None]
    wp = (sm.band(z, lo - pin, lo) + sm.band(z, hi, hi + pin))[:, None] * 0.92
    out = rgb * (1 - wp) + pin_rgb * grime * wp
    w = sm.band(z, lo, hi)[:, None] * 0.93
    return out * (1 - w) + team * grime * w


tex = wr.tex("T_Soviet_nuclear")
S = 420
views = [(90, -55), (270, -55), (60, -15), (240, -15)]
sheet = Image.new("RGB", (260 + len(views) * (S + 4), 4 + len(PIECES) * (S + 4)), (38, 38, 38))
d = ImageDraw.Draw(sheet)
for i, p in enumerate(PIECES):
    d.text((6, i * (S + 4) + S // 2), p.replace("SM_RustedRefinery_", ""), fill=(255, 255, 255))
    m = [wr.Mesh(p, (0, 0, 0), 90)]
    for j, (y, pt) in enumerate(views):
        sheet.paste(wr.render(m, tex, shade, yaw_deg=y, pitch_deg=pt, size=S), (260 + j * (S + 4), 4 + i * (S + 4)))
sheet.save(wr.WORK + "/mock/pieces_D.jpg", quality=86)
print(wr.WORK + "/mock/pieces_D.jpg")
