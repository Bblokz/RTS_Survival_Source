"""Bakes the commander select screen art (owner pick A2 "steel and cream, detailed plates", 2026-11-26).

Every piece is the worn plate from worn_plates.py with the real Frontstahl Gunmetal rim drawn over it (the rim slice
without its flat fill), at 2 texels per UI unit. Mockup: Saved/CommanderUIDesigns/build_commander_a2.py.
Output: UISkins/13_Frontstahl_Gunmetal/CommanderSelection/T_CmdSel_*.png; import with run_import_commander_ui_art.ps1.
FCommanderSelectionLook (FactionSystem/FactionSelection/CommanderSelection/CommanderSelectionLook.cpp) loads them by name;
the UI sizes below must match the sizes it draws them at.

usage: python make_commander_ui_art.py
"""
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from worn_plates import make_plate

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
SLICE = os.path.join(PROJECT, 'UISkins', '13_Frontstahl_Gunmetal', 'Slice')
OUTPUT = os.path.join(PROJECT, 'UISkins', '13_Frontstahl_Gunmetal', 'CommanderSelection')
SCALE = 2  # texels per UI unit

CREAM = (230, 223, 200)
TIER_STRIPES = {0: (88, 90, 90), 1: (127, 145, 80), 2: (95, 130, 153), 3: (185, 138, 50), 4: (156, 63, 51)}

PANEL_BASE = (40, 45, 49)
RECESS_BASE = (25, 28, 31)
ROW_BASE = (47, 51, 54)
ROW_LIT_BASE = (72, 76, 76)
PLATE_LIGHT_BASE = (58, 63, 66)


# ------------------------------------------------------------------------------------------------ helpers

def s(value):
    return int(round(value * SCALE))


def plate(w, h, seed, **options):
    """A worn plate at UI size w x h, returned at texture scale."""
    return make_plate(w, h, seed, **options).resize((s(w), s(h)), Image.LANCZOS).convert('RGBA')


def nine_slice(source_name, cut, size, border, fill=False):
    """Scales a skin slice to size (texture px). cut = source texels (t, r, b, l); border = drawn px (t, r, b, l)."""
    source = Image.open(os.path.join(SLICE, source_name)).convert('RGBA')
    sw, sh = source.size
    ct, cr, cb, cl = cut
    bt, br, bb, bl = border
    w, h = size
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    columns = ((0, cl, 0, bl), (cl, sw - cr, bl, w - br), (sw - cr, sw, w - br, w))
    rows = ((0, ct, 0, bt), (ct, sh - cb, bt, h - bb), (sh - cb, sh, h - bb, h))
    for row_index, (sy0, sy1, dy0, dy1) in enumerate(rows):
        for column_index, (sx0, sx1, dx0, dx1) in enumerate(columns):
            if row_index == 1 and column_index == 1 and not fill:
                continue
            if sx1 <= sx0 or sy1 <= sy0 or dx1 <= dx0 or dy1 <= dy0:
                continue
            piece = source.crop((sx0, sy0, sx1, sy1)).resize((dx1 - dx0, dy1 - dy0), Image.LANCZOS)
            out.alpha_composite(piece, (dx0, dy0))
    return out


def rounded_mask(size, radius):
    mask = Image.new('L', size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, size[0] - 1, size[1] - 1), radius=radius, fill=255)
    return mask


def paste_plate(canvas, plate_image, x, y, radius=0):
    if radius:
        plate_image = plate_image.copy()
        plate_image.putalpha(rounded_mask(plate_image.size, s(radius)))
    canvas.alpha_composite(plate_image, (s(x), s(y)))


def brighten(image, factor):
    rgb = np.asarray(image.convert('RGBA'), dtype=np.float32)
    rgb[:, :, :3] = np.clip(rgb[:, :, :3] * factor, 0, 255)
    return Image.fromarray(rgb.astype(np.uint8), 'RGBA')


def inset_edges(image, top_shadow=12, side_shadow=4, strength=0.75):
    """Recess: 1 unit dark outline, a faint light line inside it and a shadow falling from the top edge."""
    w, h = image.size
    shade = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    pixels = np.zeros((h, w), dtype=np.float32)
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    pixels = np.maximum(pixels, strength * np.clip(1 - ys / s(top_shadow), 0, 1) ** 1.6)
    side = np.minimum(xs, w - 1 - xs)
    pixels = np.maximum(pixels, 0.45 * np.clip(1 - side / s(side_shadow), 0, 1))
    shade.putalpha(Image.fromarray((pixels * 255).astype(np.uint8)))
    image.alpha_composite(shade)
    draw = ImageDraw.Draw(image)
    draw.rectangle((0, 0, w - 1, h - 1), outline=(7, 8, 8, 255), width=s(1))
    draw.rectangle((s(1), s(1), w - 1 - s(1), h - 1 - s(1)), outline=(150, 156, 156, 40), width=s(1))
    return image


def row_edges(image):
    """A loose plate: dark outline, a light top lip and a dark bottom lip."""
    w, h = image.size
    draw = ImageDraw.Draw(image)
    draw.rectangle((0, 0, w - 1, h - 1), outline=(6, 7, 7, 255), width=s(1))
    draw.line((s(1), s(1), w - 1 - s(1), s(1)), fill=(255, 255, 255, 26), width=s(1))
    draw.line((s(1), h - 1 - s(1), w - 1 - s(1), h - 1 - s(1)), fill=(0, 0, 0, 150), width=s(1))
    return image


def lamp_image(size=10, colour=CREAM, glow=5):
    """A lit lamp: bright core in its colour, dark bezel ring, grey outer ring and a soft glow (UI units)."""
    total = size + 2 * (2 + 1 + glow)
    image = Image.new('RGBA', (s(total), s(total)), (0, 0, 0, 0))
    centre = s(total) / 2
    glow_layer = Image.new('RGBA', image.size, (0, 0, 0, 0))
    ImageDraw.Draw(glow_layer).ellipse((centre - s(size / 2 + 3), centre - s(size / 2 + 3), centre + s(size / 2 + 3),
                                        centre + s(size / 2 + 3)), fill=colour + (150,))
    image.alpha_composite(glow_layer.filter(ImageFilter.GaussianBlur(s(glow) / 2)))
    draw = ImageDraw.Draw(image)
    radius = s(size / 2)
    draw.ellipse((centre - radius - s(3), centre - radius - s(3), centre + radius + s(3), centre + radius + s(3)), fill=(106, 112, 115, 255))
    draw.ellipse((centre - radius - s(2), centre - radius - s(2), centre + radius + s(2), centre + radius + s(2)), fill=(21, 24, 26, 255))
    core = np.zeros((s(total), s(total), 4), dtype=np.float32)
    ys, xs = np.mgrid[0:s(total), 0:s(total)].astype(np.float32)
    hx, hy = centre - radius * 0.2, centre - radius * 0.3
    distance = np.sqrt((xs - hx) ** 2 + (ys - hy) ** 2) / (radius * 1.15)
    inside = np.sqrt((xs - centre) ** 2 + (ys - centre) ** 2) <= radius
    white = np.array((255, 255, 255), dtype=np.float32)
    lamp = np.array(colour, dtype=np.float32)
    dark = lamp * 0.4
    t = np.clip(distance, 0, 1)[:, :, None]
    colour_mix = np.where(t < 0.45, white + (lamp - white) * (t / 0.45), lamp + (dark - lamp) * ((t - 0.45) / 0.55))
    core[:, :, :3] = colour_mix
    core[:, :, 3] = inside * 255
    image.alpha_composite(Image.fromarray(core.astype(np.uint8), 'RGBA'))
    return image, total


def brackets(image, colour, size=12, thickness=2):
    w, h = image.size
    draw = ImageDraw.Draw(image)
    length, width = s(size), s(thickness)
    for x, y, dx, dy in ((0, 0, 1, 1), (w - 1, 0, -1, 1), (0, h - 1, 1, -1), (w - 1, h - 1, -1, -1)):
        draw.rectangle(sorted((x, x + dx * length))[:1] + sorted((y, y + dy * (width - 1)))[:1] +
                       sorted((x, x + dx * length))[1:] + sorted((y, y + dy * (width - 1)))[1:], fill=colour + (255,))
        draw.rectangle(sorted((x, x + dx * (width - 1)))[:1] + sorted((y, y + dy * length))[:1] +
                       sorted((x, x + dx * (width - 1)))[1:] + sorted((y, y + dy * length))[1:], fill=colour + (255,))
    return image


# Pieces drawn as Slate Box brushes. Slate draws a box brush's corner and edge slices at the texture's own pixel size,
# whatever the brush's ImageSize, so these must be 1 texel per UI unit: at 2x the button's 28 unit top and bottom
# slices overlapped its 52 unit height and the centre (with the lamps) collapsed. Image brushes stay at 2x.
BOX_PIECE_PREFIXES = ('T_CmdSel_Button', 'T_CmdSel_AbilityRow', 'T_CmdSel_DescriptionWell', 'T_CmdSel_ThumbFrame')


def save(image, name):
    os.makedirs(OUTPUT, exist_ok=True)
    ui_size = (image.size[0] // SCALE, image.size[1] // SCALE)
    if name.startswith(BOX_PIECE_PREFIXES):
        image = image.resize(ui_size, Image.LANCZOS)
    image.save(os.path.join(OUTPUT, name + '.png'))
    print('baked %-32s %4dx%-4d (UI %dx%d)' % (name, image.size[0], image.size[1], ui_size[0], ui_size[1]))


# ------------------------------------------------------------------------------------------------ pieces

def side_panel(name, w, h, seed):
    canvas = Image.new('RGBA', (s(w), s(h)), (0, 0, 0, 0))
    paste_plate(canvas, plate(w - 24, h - 24, seed, base=PANEL_BASE), 12, 12)
    canvas.alpha_composite(nine_slice('T9_Theme01_T_Panel01_Dark.png', (74, 74, 74, 74), canvas.size, (s(30),) * 4))
    # Engraved header rule under the title: dark groove, light lip, a rivet at each end.
    draw = ImageDraw.Draw(canvas)
    rule_x, rule_y, rule_w = 30, 60, w - 60
    for offset, colour in ((0, (5, 6, 6, 255)), (1, (13, 15, 16, 255)), (2, (106, 112, 114, 255))):
        draw.rectangle((s(rule_x), s(rule_y + offset), s(rule_x + rule_w) - 1, s(rule_y + offset + 1) - 1), fill=colour)
    for rivet_x in (rule_x - 2, rule_x + rule_w - 5):
        rivet(canvas, rivet_x, rule_y - 2)
    # The recessed well the list sits in.
    well = inset_edges(plate(w - 48, h - 98, seed + 50, base=RECESS_BASE, rust=0.7, chips=0.5, grime=0.8))
    canvas.alpha_composite(well, (s(24), s(74)))
    draw.line((s(24), s(74 + h - 98) + 1, s(w - 24), s(74 + h - 98) + 1), fill=(255, 255, 255, 18), width=s(1))
    save(canvas, name)


def rivet(canvas, x, y, size=7):
    layer = np.zeros((s(size), s(size), 4), dtype=np.float32)
    ys, xs = np.mgrid[0:s(size), 0:s(size)].astype(np.float32)
    centre = s(size) / 2
    inside = np.sqrt((xs - centre) ** 2 + (ys - centre) ** 2) <= centre
    t = np.clip(np.sqrt((xs - centre * 0.7) ** 2 + (ys - centre * 0.7) ** 2) / (centre * 1.4), 0, 1)[:, :, None]
    light, mid, dark = np.array((196, 199, 197.)), np.array((86, 91, 93.)), np.array((18, 20, 21.))
    layer[:, :, :3] = np.where(t < 0.6, light + (mid - light) * (t / 0.6), mid + (dark - mid) * ((t - 0.6) / 0.4))
    layer[:, :, 3] = inside * 255
    canvas.alpha_composite(Image.fromarray(layer.astype(np.uint8), 'RGBA'), (s(x), s(y)))


def framed_plate(name, w, h, seed, slice_name, cut, border, plate_rect, radius, base=PLATE_LIGHT_BASE, factor=1.0, lamps=None):
    canvas = Image.new('RGBA', (s(w), s(h)), (0, 0, 0, 0))
    px, py, pw, ph = plate_rect
    paste_plate(canvas, brighten(plate(pw, ph, seed, base=base, rust=0.5), factor), px, py, radius)
    canvas.alpha_composite(nine_slice(slice_name, cut, canvas.size, tuple(s(value) for value in border)))
    for lamp_x, lamp_y in lamps or ():
        lamp, total = lamp_image(size=8, glow=4)
        canvas.alpha_composite(lamp, (s(lamp_x) - s(total) // 2, s(lamp_y) - s(total) // 2))
    save(canvas, name)


def buttons():
    w, h = 256, 52
    # Over the hollow lamp rings of the VariantBack rim (ring centres 10 units in from each end).
    lamps = ((10, 26), (w - 10, 26))
    for state, factor in (('n', 1.0), ('h', 1.22), ('p', 0.82)):
        for lit, prefix in ((False, 'T_CmdSel_Button'), (True, 'T_CmdSel_ButtonLit')):
            framed_plate('%s_%s' % (prefix, state), w, h, 34, 'Custom/T9_Custom_VariantBack_n.png', (36, 64, 36, 64),
                         (12, 22, 12, 22), (6, 6, w - 12, h - 12), 6, base=(52, 57, 60), factor=factor,
                         lamps=lamps if lit else None)


def entries():
    w, h = 328, 55
    for index in range(4):
        save(row_edges(plate(w, h, 40 + index, base=ROW_BASE, rust=0.35, chips=0.7, grime=0.7)), 'T_CmdSel_Entry_n%d' % index)
    save(row_edges(brighten(plate(w, h, 40, base=ROW_BASE, rust=0.35, chips=0.7, grime=0.7), 1.2)), 'T_CmdSel_Entry_h')
    selected = row_edges(plate(w, h, 60, base=ROW_LIT_BASE, rust=0.3, chips=0.7, grime=0.6))
    brackets(selected, CREAM)
    lamp, total = lamp_image()
    selected.alpha_composite(lamp, (s(w - 19) - s(total) // 2, s(h / 2) - s(total) // 2))
    save(selected, 'T_CmdSel_Entry_s')


def ability_rows():
    w, h = 404, 100
    for index in range(4):
        save(row_edges(plate(w, h, 50 + index, base=ROW_BASE, rust=0.35, chips=0.7, grime=0.7)), 'T_CmdSel_AbilityRow_n%d' % index)
    for state, factor in (('h', 1.0), ('p', 0.86)):
        lit = brighten(plate(w, h, 61, base=(70, 74, 74), rust=0.3, chips=0.7, grime=0.6), factor)
        draw = ImageDraw.Draw(lit)
        draw.rectangle((0, 0, s(w) - 1, s(h) - 1), outline=(0, 0, 0, 255), width=s(1))
        draw.rectangle((s(1), s(1), s(w) - 1 - s(1), s(h) - 1 - s(1)), outline=CREAM + (255,), width=s(2))
        save(lit, 'T_CmdSel_AbilityRow_%s' % state)


def tier_tags():
    w, h = 54, 24
    rng = np.random.default_rng(5)
    for tier, stripe in TIER_STRIPES.items():
        tag = np.zeros((s(h), s(w), 4), dtype=np.float32)
        ys = np.linspace(0, 1, s(h))[:, None]
        top, bottom = np.array((58, 63, 66.)), np.array((32, 36, 38.))
        tag[:, :, :3] = (top + (bottom - top) * ys[:, :, None]) * (1 + rng.normal(0, 0.05, (s(h), s(w), 1)))
        tag[:, :, 3] = 255
        image = Image.fromarray(np.clip(tag, 0, 255).astype(np.uint8), 'RGBA')
        draw = ImageDraw.Draw(image)
        draw.rectangle((0, 0, s(w) - 1, s(h) - 1), outline=(109, 116, 119, 255), width=s(1))
        draw.line((s(1), s(1), s(w) - s(2), s(1)), fill=(255, 255, 255, 38), width=s(1))
        draw.rectangle((0, 0, s(5) - 1, s(h) - 1), fill=stripe + (255,))
        save(image, 'T_CmdSel_TierTag_%d' % tier)


def small_parts():
    lamp, _ = lamp_image()
    save(lamp, 'T_CmdSel_Lamp')
    # Thumbnail frame: grey outer line, black inner line, open centre (box brush, 2 unit margins).
    frame = Image.new('RGBA', (s(16), s(16)), (0, 0, 0, 0))
    draw = ImageDraw.Draw(frame)
    draw.rectangle((0, 0, s(16) - 1, s(16) - 1), outline=(91, 97, 100, 255), width=s(1))
    draw.rectangle((s(1), s(1), s(15) - 1, s(15) - 1), outline=(0, 0, 0, 255), width=s(1))
    save(frame, 'T_CmdSel_ThumbFrame')
    save(nine_slice('T9_Theme01_T_Frame01.png', (54, 54, 54, 54), (s(468), s(576)), (s(40),) * 4), 'T_CmdSel_PortraitFrame')
    # Dark inner edge over the portrait so the render sinks into the frame.
    w, h = 432, 540
    ys, xs = np.mgrid[0:s(h), 0:s(w)].astype(np.float32)
    edge = np.minimum(np.minimum(xs, s(w) - 1 - xs), np.minimum(ys, s(h) - 1 - ys))
    alpha = 0.55 * np.clip(1 - edge / s(40), 0, 1) ** 1.8
    shade = np.zeros((s(h), s(w), 4), dtype=np.uint8)
    shade[:, :, 3] = (alpha * 255).astype(np.uint8)
    save(Image.fromarray(shade, 'RGBA'), 'T_CmdSel_PortraitShade')
    description = inset_edges(plate(580, 70, 33, base=RECESS_BASE, rust=0.8), top_shadow=10)
    draw = ImageDraw.Draw(description)
    draw.rectangle((0, 0, s(580) - 1, s(70) - 1), outline=(61, 66, 68, 255), width=s(1))
    save(description, 'T_CmdSel_DescriptionWell')


def main():
    side_panel('T_CmdSel_SidePanel_Left', 392, 848, 11)
    side_panel('T_CmdSel_SidePanel_Right', 480, 848, 12)
    framed_plate('T_CmdSel_TitlePlate', 500, 76, 31, 'T9_Theme01_T_Title02.png', (61, 72, 61, 72), (38, 46, 38, 46), (12, 12, 476, 52), 8)
    framed_plate('T_CmdSel_NamePlate', 500, 60, 32, 'T9_Theme01_T_Panel_Tip02.png', (51, 72, 51, 72), (30, 40, 30, 40), (12, 10, 476, 40), 6)
    buttons()
    entries()
    ability_rows()
    tier_tags()
    small_parts()


if __name__ == '__main__':
    main()
