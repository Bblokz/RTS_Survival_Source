"""Draws the two HQ glyphs the owner asked for (2026-11-27) in the Set08_FlatStencil format the placard engraver
reads (enamel_handmade.icon_masks): light grey fill, dark outline / inner lines, cyan accent, transparent background.

  T_HQCrane_Icon.png         tower crane with the hook block as accent (HQ: builds the base)
  T_ResourceDropOff_Icon.png Radixite crystals + metal ingots + a vehicle-part cog under drop-off chevrons

Usage: python hq_glyphs.py   (writes into ICON_SET next to the other stencil glyphs; existing glyphs are untouched)
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import icon_backgrounds as ib  # noqa: E402

N = 1024
OUT_SIZE = 256
FILL = (214, 216, 222, 255)
LINE = (16, 17, 20, 255)
CYAN = (40, 200, 240, 255)
W = 20  # outline width at 1024 px


def poly(draw, points, fill=FILL, width=W):
    draw.polygon(points, fill=fill, outline=LINE, width=width)


def rect(draw, x0, y0, x1, y1, fill=FILL, width=W):
    draw.rectangle((x0, y0, x1, y1), fill=fill, outline=LINE, width=width)


def line(draw, points, width=10, fill=LINE):
    draw.line(points, fill=fill, width=width, joint="curve")


def crane():
    """Chunky like the other stencil glyphs: few, thick members so it still reads at placard size."""
    image = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    mast_l, mast_r, jib_top, jib_bottom = 300, 450, 220, 330
    # Apex and its tie bars to both jib ends.
    poly(draw, [(mast_l + 20, jib_top), (375, 70), (mast_r - 20, jib_top)])
    line(draw, [(375, 84), (110, jib_top + 10)], width=26)
    line(draw, [(375, 84), (930, jib_top + 10)], width=26)
    # Jib: thick truss, three wide bays.
    rect(draw, 90, jib_top, 940, jib_bottom)
    for x0 in (470, 625, 780):
        line(draw, [(x0, jib_bottom - 10), (x0 + 77, jib_top + 12), (x0 + 155, jib_bottom - 10)], width=16)
    # Counterweight on the short arm.
    rect(draw, 90, jib_bottom - 6, 250, 470)
    line(draw, [(90, 400), (250, 400)], width=14)
    # Mast: lattice tower with three X bays.
    rect(draw, mast_l, jib_bottom - 6, mast_r, 860)
    for y in (350, 520, 690):
        line(draw, [(mast_l + 14, y), (mast_r - 14, y + 160)], width=16)
        line(draw, [(mast_r - 14, y), (mast_l + 14, y + 160)], width=16)
    # Foot.
    poly(draw, [(210, 850), (540, 850), (600, 950), (150, 950)])
    # Trolley, cable and the hook block with a hanging crate (accent).
    rect(draw, 760, jib_bottom - 6, 860, jib_bottom + 50)
    line(draw, [(810, jib_bottom + 50), (810, 560)], width=22)
    rect(draw, 690, 560, 930, 760, fill=CYAN)
    line(draw, [(690, 660), (930, 660)], width=14)
    line(draw, [(810, 560), (810, 760)], width=14)
    return image


def crystal(draw, cx, base, width, height, tilt):
    half = width / 2
    top = (cx + tilt, base - height)
    points = [(cx - half, base), (cx - half + tilt * 0.6, base - height * 0.78), top,
              (cx + half + tilt * 0.6, base - height * 0.78), (cx + half, base)]
    poly(draw, points)
    # Lit facet as accent.
    facet = [(cx, base - 10), (cx + tilt * 0.75, base - height * 0.8), top, (cx + half * 0.45 + tilt * 0.7, base - height * 0.78),
             (cx + half * 0.45, base - 10)]
    draw.polygon(facet, fill=CYAN)
    line(draw, [(cx, base - 6), (cx + tilt * 0.75, base - height * 0.8), top], width=8)


def cog(draw, cx, cy, radius, teeth=9):
    points = []
    for i in range(teeth * 4):
        angle = 2 * math.pi * i / (teeth * 4)
        r = radius if (i % 4) in (0, 1) else radius * 0.78
        points.append((cx + r * math.cos(angle), cy + r * math.sin(angle)))
    poly(draw, points)
    draw.ellipse((cx - radius * 0.36, cy - radius * 0.36, cx + radius * 0.36, cy + radius * 0.36),
                 fill=(0, 0, 0, 0), outline=LINE, width=W)
    for i in range(3):
        angle = 2 * math.pi * i / 3 + 0.4
        line(draw, [(cx + radius * 0.4 * math.cos(angle), cy + radius * 0.4 * math.sin(angle)),
                    (cx + radius * 0.62 * math.cos(angle), cy + radius * 0.62 * math.sin(angle))], width=8)


def ingot(draw, x, y, width, height):
    inset = width * 0.14
    poly(draw, [(x, y + height), (x + inset, y), (x + width - inset, y), (x + width, y + height)])
    line(draw, [(x + inset + 10, y + 16), (x + width - inset - 10, y + 16)], width=8)


def drop_off():
    image = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    # Drop-off chevrons (accent).
    for i, y in enumerate((60, 170)):
        chevron = [(440, y), (560, y + 80), (680, y), (680, y + 70), (560, y + 150), (440, y + 70)]
        draw.polygon(chevron, fill=CYAN, outline=LINE, width=W)
    # Cog (vehicle parts) behind on the right, crystals (Radixite) on the left, ingots (metal) in front.
    cog(draw, 770, 520, 200)
    crystal(draw, 200, 730, 170, 330, -20)
    crystal(draw, 345, 700, 180, 380, 12)
    crystal(draw, 105, 760, 120, 210, -30)
    ingot(draw, 250, 770, 290, 125)
    ingot(draw, 540, 770, 290, 125)
    ingot(draw, 395, 645, 290, 125)
    rect(draw, 190, 895, 870, 950)
    return image


def save(image, name):
    image = image.resize((OUT_SIZE, OUT_SIZE), Image.LANCZOS)
    path = ib.ICON_SET / name
    image.save(path)
    print(path)


if __name__ == "__main__":
    save(crane(), "T_HQCrane_Icon.png")
    save(drop_off(), "T_ResourceDropOff_Icon.png")
