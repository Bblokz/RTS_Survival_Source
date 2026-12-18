"""stripe_mock.py: team colour stripe variants on the Soviet wall (software render) -> Saved/WallTeamColor/mock/stripes.jpg.
A stripe is a band of object-space height on the vertical faces (|normal z| < 0.5), painted in the team colour with the
texture's grime kept; optional dark pinstripes above and below."""
import numpy as np
from PIL import Image, ImageDraw

import wallrender as wr

TEAM = {"Blue": np.array([0.16, 0.30, 0.82]), "Red": np.array([0.80, 0.10, 0.08]),
        "Yellow": np.array([0.92, 0.76, 0.14])}
LUMA = np.array([0.30, 0.59, 0.11])
# name: (bottom m, top m, pinstripe m or 0, pinstripe colour)
VARIANTS = {
    "A plain 0.9-1.4 m": (0.9, 1.4, 0.0, None),
    "B 0.9-1.4 m, dark pinstripes": (0.9, 1.4, 0.07, np.array([0.06, 0.06, 0.06])),
    "C 0.8-1.6 m, bone pinstripes": (0.8, 1.6, 0.06, np.array([0.80, 0.76, 0.66])),
    "D 1.8-2.3 m (higher), dark pins": (1.8, 2.3, 0.07, np.array([0.06, 0.06, 0.06])),
    "E 0.6-1.6 m (wide), dark pins": (0.6, 1.6, 0.09, np.array([0.06, 0.06, 0.06])),
}


def band(z, lo, hi, soft=0.015):
    return np.clip((z - lo) / soft + 0.5, 0, 1) * np.clip((hi - z) / soft + 0.5, 0, 1)


def make_shade(variant, team):
    lo, hi, pin, pin_rgb = VARIANTS[variant]

    def shade(rgb, pos, n):
        if abs(n[2]) > 0.5:
            return rgb
        z = pos[:, 2]
        lum = rgb @ LUMA
        grime = np.clip(0.55 + 1.3 * (lum - 0.22), 0.45, 1.1)[:, None]
        out = rgb.copy()
        if pin:
            wp = (band(z, lo - pin, lo) + band(z, hi, hi + pin))[:, None] * 0.92
            out = out * (1 - wp) + pin_rgb * grime * wp
        w = band(z, lo, hi)[:, None] * 0.93
        return out * (1 - w) + team * grime * w
    return shade


def scene():
    # two straight walls end to end, turned so their long side faces the RTS camera
    return [wr.Mesh("SM_RustedRefinery_WalkableWall", (0, 0, 0), 90),
            wr.Mesh("SM_RustedRefinery_WalkableWall", (12.2, 0, 0), 90)]


if __name__ == "__main__":
    tex = wr.tex("T_Soviet_nuclear")
    walls = scene()
    S, H = 620, 330
    centre = np.array([7.0, 1.3, 3.0])
    cols = [("Blue, RTS camera, plain side", "Blue", 90, -55, 1), ("Blue, RTS camera, panel side", "Blue", 270, -55, 1),
            ("Red, RTS camera (red on red camo)", "Red", 90, -55, 1), ("Yellow, ground level", "Yellow", 70, -8, 1),
            ("Blue, zoomed-out RTS size", "Blue", 90, -55, 1)]
    rows = [("Stock", None)] + [(v, v) for v in VARIANTS]
    sheet = Image.new("RGB", (200 + len(cols) * (S + 6), 24 + len(rows) * (H + 6)), (38, 38, 38))
    d = ImageDraw.Draw(sheet)
    for j, c in enumerate(cols):
        d.text((200 + j * (S + 6) + 6, 6), c[0], fill=(255, 255, 255))
    for i, (label, v) in enumerate(rows):
        d.text((6, 24 + i * (H + 6) + H // 2), label, fill=(255, 255, 255))
        for j, (_, team, yaw, pitch, zoom) in enumerate(cols):
            shade = None if v is None else make_shade(v, TEAM[team])
            im = wr.render(walls, tex, shade, yaw_deg=yaw, pitch_deg=pitch, size=S, extent=15.0 * zoom, centre=centre)
            im = im.crop((0, (S - H) // 2, S, (S + H) // 2))
            if j == len(cols) - 1:
                im = im.resize((S // 5, H // 5), Image.LANCZOS).resize((S, H), Image.NEAREST)
            sheet.paste(im, (200 + j * (S + 6), 24 + i * (H + 6)))
    sheet.save(wr.WORK + "/mock/stripes.jpg", quality=88)
    print(wr.WORK + "/mock/stripes.jpg")
