"""Four Flak 88 veterancy camo drafts, all from the Panzer III's D "Rangkeile" look (dark grey + black splinters,
team-colour red bars, light chipped edges), each with its own Flak marks:

  F1 Abschussringe  white kill rings on the barrel behind a red band, white kill bars on the rear drums
  F2 Eisernes Kreuz iron crosses on red discs on the four wheel drums, gold barrel rings (the Panzer III medal line)
  F3 Blitzbahn      red lightning zigzags along the carriage instead of bars, white aircraft tallies on the drums
  F4 Wolfszahn      black base, a red wolf's-teeth belt round the gun, white Wolfsangel runes, black barrel, red rings

The barrel has texels for x -1..2.5 m only; the front 1.5 m is stretched from a few texels, so rings sit ahead of
the cradle (x 1.5-2.45 m).

Usage: python make_flak88_drafts.py <flak88 folder>  (writes drafts/F*.png and drafts_sheet.jpg)
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import flak88_paint as fp
from flak88_paint import RED, DARK, BLACK, WHITE, GOLD, SILVER, ENAMEL, CHIP, MID

FOLDER = sys.argv[1]
canvas = fp.Flak88Canvas(FOLDER)
renderer = fp.Flak88Renderer(os.path.join(FOLDER, "mesh", "flak88_parts.npz"))
STAMP = 512
# Drum tops (the four mudguards over the twin wheels), seen from above in the RTS view.
DRUMS = [(2.85, 1.27, 1.1), (2.85, -1.27, 1.1), (-2.55, 1.27, 1.12), (-2.55, -1.27, 1.12)]


def rgba(colour, alpha=255):
    return tuple(int(c * 255 + 0.5) for c in colour) + (alpha,)


def cross_pattee(draw, cx, cy, radius, centre_half, tip_half, fill):
    c = np.array([cx, cy])
    for arm in range(4):
        a = np.radians(arm * 90)
        d = np.array([np.cos(a), -np.sin(a)])
        side = np.array([-d[1], d[0]])
        mid = c + d * radius * 0.45
        mid_half = centre_half + (tip_half - centre_half) * 0.28
        tip = c + d * radius
        draw.polygon([tuple(c - side * centre_half), tuple(mid - side * mid_half), tuple(tip - side * tip_half),
                      tuple(tip + side * tip_half), tuple(mid + side * mid_half), tuple(c + side * centre_half)],
                     fill=fill)
    draw.rectangle([cx - centre_half, cy - centre_half, cx + centre_half, cy + centre_half], fill=fill)


def iron_cross_stamp():
    image = Image.new("RGBA", (STAMP, STAMP), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    s = STAMP / 2
    draw.ellipse([s * 0.04, s * 0.04, STAMP - s * 0.04, STAMP - s * 0.04], fill=rgba(RED))
    cross_pattee(draw, s, s, s * 0.82, s * 0.82 * 0.17, s * 0.82 * 0.46, rgba(SILVER))
    cross_pattee(draw, s, s, s * 0.82 * 0.85, s * 0.82 * 0.10, s * 0.82 * 0.37, rgba(ENAMEL))
    return image


def aircraft(draw, cx, cy, span, fill):
    """Top-down aircraft silhouette (wings, fuselage, tailplane), nose up."""
    w = span
    draw.polygon([(cx - w * 0.5, cy - w * 0.02), (cx + w * 0.5, cy - w * 0.02), (cx + w * 0.46, cy + w * 0.1),
                  (cx - w * 0.46, cy + w * 0.1)], fill=fill)
    draw.polygon([(cx - w * 0.06, cy - w * 0.32), (cx + w * 0.06, cy - w * 0.32), (cx + w * 0.04, cy + w * 0.42),
                  (cx - w * 0.04, cy + w * 0.42)], fill=fill)
    draw.polygon([(cx - w * 0.2, cy + w * 0.34), (cx + w * 0.2, cy + w * 0.34), (cx + w * 0.18, cy + w * 0.42),
                  (cx - w * 0.18, cy + w * 0.42)], fill=fill)


def tally_stamp(count):
    """Aircraft kill tallies in two rows, white, with a red underline bar."""
    image = Image.new("RGBA", (STAMP, STAMP), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    per_row = (count + 1) // 2
    span = STAMP / (per_row + 0.6)
    for i in range(count):
        row, column = divmod(i, per_row)
        aircraft(draw, span * (column + 0.8), STAMP * (0.3 + 0.36 * row), span * 0.82, rgba(WHITE))
    draw.rectangle([STAMP * 0.06, STAMP * 0.84, STAMP * 0.94, STAMP * 0.94], fill=rgba(RED))
    return image


def wolfsangel_stamp():
    """The Wolfsangel rune (point-symmetric, so it reads the same on mirrored drums), white with a red ring."""
    image = Image.new("RGBA", (STAMP, STAMP), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    s = STAMP / 2
    draw.ellipse([s * 0.06, s * 0.06, STAMP - s * 0.06, STAMP - s * 0.06], outline=rgba(RED), width=int(STAMP * 0.07))
    w = STAMP * 0.075
    top, bottom = STAMP * 0.2, STAMP * 0.8
    draw.rectangle([s - w / 2, top, s + w / 2, bottom], fill=rgba(WHITE))
    hook = STAMP * 0.16
    draw.polygon([(s - w / 2, top), (s - w / 2 - hook, top + hook), (s - w / 2 - hook, top + hook + w * 1.2),
                  (s - w / 2, top + w * 1.2)], fill=rgba(WHITE))
    draw.polygon([(s + w / 2, bottom), (s + w / 2 + hook, bottom - hook), (s + w / 2 + hook, bottom - hook - w * 1.2),
                  (s + w / 2, bottom - w * 1.2)], fill=rgba(WHITE))
    bar = STAMP * 0.2
    draw.polygon([(s - bar, s + bar * 0.35), (s - bar + w, s + bar * 0.35), (s + bar, s - bar * 0.35),
                  (s + bar - w, s - bar * 0.35)], fill=rgba(WHITE))
    return image


def drum_stamps(layer, image, size, drums=DRUMS):
    hits = 0
    for centre in drums:
        hits += canvas.stamp(layer, image, centre, (0, 0, 1), (1, 0, 0), size, max_offset=0.45, min_facing=0.25,
                             allow_shared=True)
    return hits


def tri(x):
    return np.abs((x % 1.0) - 0.5) * 2


def kill_bar_stamp(count):
    """Rows of white kill bars (Abschussbalken) over a red underline."""
    image = Image.new("RGBA", (STAMP, STAMP), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    per_row = (count + 1) // 2
    pitch = STAMP * 0.8 / per_row
    for i in range(count):
        row, column = divmod(i, per_row)
        x = STAMP * 0.1 + pitch * (column + 0.2)
        y = STAMP * (0.12 + 0.36 * row)
        draw.rectangle([x, y, x + pitch * 0.45, y + STAMP * 0.28], fill=rgba(WHITE))
    draw.rectangle([STAMP * 0.06, STAMP * 0.84, STAMP * 0.94, STAMP * 0.94], fill=rgba(RED))
    return image


def f1():
    layer = canvas.rangkeile(seed=40)
    canvas.barrel_rings(layer, 10, WHITE, start_x=1.75, pitch=0.065, width=0.03, band=(RED, 1.55, 1.68))
    drum_stamps(layer, kill_bar_stamp(10), 0.7, drums=DRUMS[2:])
    return layer


def f2():
    layer = canvas.rangkeile(seed=40)
    canvas.barrel_rings(layer, 6, GOLD, start_x=1.75, pitch=0.08, width=0.035, band=(RED, 2.25, 2.42))
    drum_stamps(layer, iron_cross_stamp(), 0.72)
    return layer


def f3():
    layer = canvas.rangkeile(seed=52, bar_share=0.0)
    p = canvas.pos
    # Lightning bands: zigzag centre lines running along the gun, wrapping drums and beams alike.
    s = p[:, 2] * 0.8 + np.abs(p[:, 1]) * 0.6 + 0.16 * (tri(p[:, 0] / 0.55) - 0.5)
    bolt = fp.smoothstep(0.012, -0.012, np.abs((s % 0.55) - 0.275) - 0.085)
    bolt *= fp.smoothstep(0.3, 0.4, canvas.noise(1.4, 61, 1))        # most runs carry a bolt
    layer = layer * (1 - bolt[:, None]) + RED * bolt[:, None]
    for i in range(4):
        canvas.barrel_rings(layer, 1, WHITE if i % 2 == 0 else RED, start_x=1.7 + i * 0.12, pitch=0.0, width=0.1)
    drum_stamps(layer, tally_stamp(8), 0.78, drums=DRUMS[:2])
    return layer


def f4():
    layer = canvas.rangkeile(seed=71, bar_share=0.0, splinter_share=0.55)
    layer[np.all(layer == DARK, axis=1)] = BLACK * 1.4
    layer = np.where(np.all(np.isclose(layer, BLACK), axis=1)[:, None], MID * 0.85, layer)
    p = canvas.pos
    teeth_top = 0.45 + 0.32 * (1 - tri(p[:, 0] / 0.62))
    belt = fp.smoothstep(0.01, -0.01, np.maximum(0.36 - p[:, 2], p[:, 2] - teeth_top))
    belt = np.maximum(belt, fp.smoothstep(0.01, -0.01, np.abs(p[:, 2] - 0.31) - 0.025))
    layer = layer * (1 - belt[:, None]) + RED * belt[:, None]
    canvas.barrel_rings(layer, 1, BLACK * 0.8, start_x=1.5, pitch=0.0, width=2.0)
    canvas.barrel_rings(layer, 3, RED, start_x=2.0, pitch=0.07, width=0.035)
    drum_stamps(layer, wolfsangel_stamp(), 0.7)
    return layer


DRAFTS = [("F1_Abschussringe", f1, "white kill rings behind a red band on the barrel, white kill bars on the rear drums"),
          ("F2_EisernesKreuz", f2, "iron crosses on red discs on the wheel drums, gold barrel rings"),
          ("F3_Blitzbahn", f3, "red lightning zigzags along the carriage, aircraft tallies on the front drums"),
          ("F4_Wolfszahn", f4, "black + grey splinters, red wolf's-teeth belt, Wolfsangel runes on the drums")]

if __name__ == "__main__":
    views = [("RTS camera", 70, -62, None), ("RTS, blue team", 70, -62, (0.02, 0.1, 0.85)),
             ("Side", 90, -22, None), ("Front", 0, -30, None)]
    cell = 520
    label = 260
    sheet = Image.new("RGB", (label + cell * len(views), 40 + cell * (len(DRAFTS) + 1)), (22, 22, 24))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.truetype("arialbd.ttf", 26)
    small = ImageFont.truetype("arial.ttf", 17)
    for column, (title, *_rest) in enumerate(views):
        draw.text((label + column * cell + 10, 8), title, fill=(235, 235, 235), font=font)
    rows = [("Today", None, "current Brummbar camo")] + DRAFTS
    for row, (name, painter, blurb) in enumerate(rows):
        if painter is None:
            texture = fp.load_texture(os.path.join(FOLDER, "Brummbar_Yelow_Camo.png"))
        else:
            canvas.finish(painter(), name)
            texture = fp.load_texture(os.path.join(FOLDER, "drafts", name + ".png"))
        y = 40 + row * cell
        draw.text((12, y + cell / 2 - 40), name, fill=(235, 235, 235), font=font)
        words, line, lines = blurb.split(), "", []
        for word in words:
            if len(line) + len(word) > 24:
                lines.append(line)
                line = ""
            line += word + " "
        lines.append(line)
        for i, text in enumerate(lines):
            draw.text((12, y + cell / 2 + i * 22), text, fill=(190, 190, 190), font=small)
        for column, (_title, yaw, pitch, team) in enumerate(views):
            image = renderer.render(texture, yaw_deg=yaw, pitch_deg=pitch, size=cell, extent=7.6, team=team)
            sheet.paste(image, (label + column * cell, y))
    sheet.save(os.path.join(FOLDER, "drafts_sheet.jpg"), quality=90)
    print("written", [d[0] for d in DRAFTS])
