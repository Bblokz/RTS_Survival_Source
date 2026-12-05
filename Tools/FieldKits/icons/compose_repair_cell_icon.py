"""Composes the Radixite Repair Cell field kit research icon in the tech-icon look (180 px neon hex, a cut-out PBR
render, a small white-outlined badge). Three options, A/B/C, plus a pick sheet.

Cell renders: Source/Tools/FieldKits/repair_cell/icon_render_cell.py (Cycles, pbr_icon_lib studio rig) in
Saved/FieldKits/RepairCell/IconRenders. Unit render: Saved/ClaudeExports/TechIcons/renders/PzIII_J_color/mask.png.

    python compose_repair_cell_icon.py [out_dir]
Writes out_dir/T_TechIcon_FieldKitRadixRepairCell_<A|B|C>.png (180 px), _<X>_540.png previews and RepairCell_Pick.png.
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

RENDERS = Path("D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/TechIcons/renders")
CELL_RENDERS = Path("D:/UE5Projects/RTS_Survival/Saved/FieldKits/RepairCell/IconRenders")
OUT = Path(sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Saved/FieldKits/Icons")
SIZE = 180
SS = 4
CANVAS = SIZE * SS

# Hex measured from the existing T_Ger_Tech_* icons (180 px): pointy left/right, flat top/bottom.
HEX_OUTER = [(2, 90), (47, 10), (133, 10), (178, 90), (133, 170), (47, 170)]
HEX_INSET = 9
PALETTES = {
    # line core, line glow, fill centre, fill edge
    "blue": ((150, 205, 255), (0, 132, 255), (18, 78, 140), (3, 40, 82)),
    "green": ((170, 255, 185), (0, 210, 80), (20, 110, 52), (4, 52, 24)),
}
RADIX_GREEN = (90, 255, 140)
# Pz III J render (1024 px): centre of the rear engine deck on screen.
PZIII_REAR_DECK = (372.0, 496.0)


def scaled(points, inset=0.0):
    cx, cy = SIZE / 2, SIZE / 2
    result = []
    for x, y in points:
        dx, dy = x - cx, y - cy
        length = math.hypot(dx, dy)
        factor = (length - inset * 1.12) / length if length else 1.0
        result.append(((cx + dx * factor) * SS, (cy + dy * factor) * SS))
    return result


def hex_mask(inset=0.0):
    mask = Image.new("L", (CANVAS, CANVAS), 0)
    ImageDraw.Draw(mask).polygon(scaled(HEX_OUTER, inset), fill=255)
    return mask


def hex_plate(palette):
    core, glow, centre, edge = PALETTES[palette]
    plate = Image.new("RGBA", (CANVAS, CANVAS), (0, 0, 0, 0))
    fill = Image.new("RGBA", (CANVAS, CANVAS))
    pixels = fill.load()
    half = CANVAS / 2
    for y in range(CANVAS):
        for x in range(CANVAS):
            t = min(1.0, math.hypot(x - half, y - half) / (half * 0.95))
            t = t * t
            pixels[x, y] = tuple(int(centre[i] * (1 - t) + edge[i] * t) for i in range(3)) + (196,)
    plate.paste(fill, (0, 0), hex_mask(1.5))
    for inset, width, colour, glow_radius, glow_strength in ((0.0, 3.2, core, 9, 1.0), (HEX_INSET, 1.6, glow, 5, 0.7)):
        line = Image.new("L", (CANVAS, CANVAS), 0)
        pts = scaled(HEX_OUTER, inset + width / 2)
        ImageDraw.Draw(line).line(pts + [pts[0]], fill=255, width=int(width * SS), joint="curve")
        halo = line.filter(ImageFilter.GaussianBlur(glow_radius * SS / 2))
        halo = halo.point(lambda v: min(255, int(v * 2.2 * glow_strength)))
        plate.alpha_composite(Image.merge("RGBA", (*[Image.new("L", line.size, c) for c in glow], halo)))
        plate.alpha_composite(Image.merge("RGBA", (*[Image.new("L", line.size, c) for c in colour], line)))
    return plate


def load_unit(name):
    colour = Image.open(RENDERS / f"{name}_color.png").convert("RGB")
    mask = Image.open(RENDERS / f"{name}_mask.png").convert("L").resize(colour.size)
    mask = mask.point(lambda v: 0 if v < 2 else min(255, (v - 2) * 64)).filter(ImageFilter.GaussianBlur(0.7))
    colour = Image.eval(colour, lambda v: max(0, min(255, int((v - 110) * 1.18 + 118))))
    unit = colour.copy()
    unit.putalpha(mask)
    return unit


def load_cell(view):
    """Cycles render with alpha: steel pulled down to the in-game dark grey, the radixite glow kept bright."""
    cell = Image.open(CELL_RENDERS / f"RadixRepairCell_{view}.png").convert("RGBA")
    rgb = Image.eval(cell.convert("RGB"), lambda v: int(v * 0.58) if v < 170 else min(255, int(99 + (v - 170) * 1.9)))
    rgb.putalpha(cell.getchannel("A"))
    return rgb


def place(canvas, image, box_width, centre, shadow=True):
    """Scales the image so its alpha bbox is box_width canvas px wide; returns the source->canvas transform."""
    left, top, right, bottom = image.getbbox()
    scale = box_width / (right - left)
    resized = image.resize((int(image.width * scale), int(image.height * scale)), Image.LANCZOS)
    bbox_centre = ((left + right) / 2 * scale, (top + bottom) / 2 * scale)
    offset = (int(centre[0] - bbox_centre[0]), int(centre[1] - bbox_centre[1]))
    if shadow:
        drop = Image.new("RGBA", resized.size, (0, 0, 0, 0))
        drop.putalpha(resized.getchannel("A").filter(ImageFilter.GaussianBlur(6 * SS)).point(lambda v: int(v * 0.55)))
        canvas.alpha_composite(drop, (offset[0] + 3 * SS, offset[1] + 5 * SS))
    canvas.alpha_composite(resized, offset)
    return lambda p: (p[0] * scale + offset[0], p[1] * scale + offset[1]), scale


def glow_under(canvas, centre, radius, colour, strength=0.75):
    """Radixite light pooling around the cell."""
    layer = Image.new("L", canvas.size, 0)
    ImageDraw.Draw(layer).ellipse([centre[0] - radius, centre[1] - radius * 0.6, centre[0] + radius,
                                   centre[1] + radius * 0.6], fill=255)
    layer = layer.filter(ImageFilter.GaussianBlur(radius * 0.45)).point(lambda v: int(v * strength))
    halo = Image.new("RGBA", canvas.size, colour + (0,))
    halo.putalpha(layer)
    canvas.alpha_composite(halo)


def outlined(layer, outline=(10, 14, 20, 255), radius=2):
    """Dark outline under white glyphs, like the existing badges."""
    alpha = layer.getchannel("A").filter(ImageFilter.MaxFilter(radius * 2 * SS + 1))
    base = Image.new("RGBA", layer.size, outline)
    base.putalpha(alpha)
    base.alpha_composite(layer)
    return base


def clip_to_frame(image):
    alpha = ImageChops.multiply(image.getchannel("A"), hex_mask(-2.0))
    image.putalpha(alpha)
    return image


def wrench_polygon(centre, size, angle_deg):
    """Open-ended wrench: handle plus a jaw ring with a notch, rotated."""
    layer = Image.new("L", (int(size * 2.2), int(size * 2.2)), 0)
    draw = ImageDraw.Draw(layer)
    c = size * 1.1
    handle_width = size * 0.24
    draw.rounded_rectangle([c - handle_width / 2, c - size * 0.30, c + handle_width / 2, c + size * 0.95],
                           radius=handle_width / 2, fill=255)
    jaw = size * 0.42
    draw.ellipse([c - jaw, c - size * 0.62 - jaw, c + jaw, c - size * 0.62 + jaw], fill=255)
    notch = size * 0.17
    draw.rectangle([c - notch, c - size * 0.62 - jaw - 2, c + notch, c - size * 0.62 + notch * 0.4], fill=0)
    layer = layer.rotate(angle_deg, resample=Image.BICUBIC, center=(c, c))
    return layer, (int(centre[0] - c), int(centre[1] - c))


def wrench_badge(canvas, at, size, colour):
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    mask, offset = wrench_polygon(at, size, -45.0)
    solid = Image.new("RGBA", mask.size, colour)
    solid.putalpha(mask)
    layer.alpha_composite(solid, offset)
    glow = layer.getchannel("A").filter(ImageFilter.GaussianBlur(4 * SS))
    halo = Image.new("RGBA", canvas.size, RADIX_GREEN + (0,))
    halo.putalpha(glow.point(lambda v: int(v * 0.8)))
    canvas.alpha_composite(halo)
    canvas.alpha_composite(outlined(layer))


def repair_cross_badge(canvas, at, size, colour):
    """Plus sign inside a circular arrow: self-repair."""
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    x, y = at
    arm, thickness = size * 0.30, size * 0.13
    draw.rectangle([x - arm, y - thickness, x + arm, y + thickness], fill=colour)
    draw.rectangle([x - thickness, y - arm, x + thickness, y + arm], fill=colour)
    radius = size * 0.55
    width = int(size * 0.11)
    draw.arc([x - radius, y - radius, x + radius, y + radius], start=-60, end=230, fill=colour, width=width)
    angle = math.radians(230)
    tip_base = (x + radius * math.cos(angle), y + radius * math.sin(angle))
    head = size * 0.2
    direction = angle + math.pi / 2
    tip = (tip_base[0] + math.cos(direction) * head, tip_base[1] + math.sin(direction) * head)
    side = (math.cos(angle) * head * 0.8, math.sin(angle) * head * 0.8)
    draw.polygon([tip, (tip_base[0] + side[0], tip_base[1] + side[1]), (tip_base[0] - side[0], tip_base[1] - side[1])],
                 fill=colour)
    glow = layer.getchannel("A").filter(ImageFilter.GaussianBlur(4 * SS))
    halo = Image.new("RGBA", canvas.size, RADIX_GREEN + (0,))
    halo.putalpha(glow.point(lambda v: int(v * 0.8)))
    canvas.alpha_composite(halo)
    canvas.alpha_composite(outlined(layer))


def rising_sparks(canvas, centre, spread, colour, count=6):
    """Small upward chevrons: health flowing back (kept inside the hex)."""
    target = canvas
    canvas = Image.new("RGBA", target.size, (0, 0, 0, 0))
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    for index in range(count):
        t = index / max(1, count - 1)
        x = centre[0] + (t - 0.5) * spread + (8 * SS if index % 2 else -6 * SS)
        y = centre[1] - (index % 3) * 9 * SS
        s = (5 + (index % 2) * 2) * SS
        draw.line([(x - s, y + s * 0.7), (x, y), (x + s, y + s * 0.7)], fill=colour + (255,), width=int(1.6 * SS),
                  joint="curve")
    glow = layer.getchannel("A").filter(ImageFilter.GaussianBlur(3 * SS))
    halo = Image.new("RGBA", canvas.size, colour + (0,))
    halo.putalpha(glow.point(lambda v: min(255, int(v * 1.8))))
    canvas.alpha_composite(halo)
    canvas.alpha_composite(layer)
    target.alpha_composite(clip_to_frame(canvas))


def option_a():
    """Green hex, the cell (three-quarter) large, white wrench badge."""
    canvas = hex_plate("green")
    glow_under(canvas, (90 * SS, 104 * SS), 52 * SS, RADIX_GREEN, 0.45)
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    place(layer, load_cell("quarter"), 140 * SS, (88 * SS, 90 * SS))
    canvas.alpha_composite(clip_to_frame(layer))
    wrench_badge(canvas, (146 * SS, 136 * SS), 28 * SS, (255, 255, 255, 255))
    return canvas


def option_b():
    """Blue hex, Pz III J with the cell glowing on its rear deck, wrench badge."""
    canvas = hex_plate("blue")
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    to_canvas, scale = place(layer, load_unit("PzIII_J"), 140 * SS, (90 * SS, 96 * SS))
    deck = to_canvas(PZIII_REAR_DECK)
    glow_under(layer, (deck[0], deck[1] + 4 * SS), 24 * SS, RADIX_GREEN, 0.7)
    # Shown larger than true scale so it reads at 180 px.
    place(layer, load_cell("quarter"), 56 * SS, (deck[0], deck[1] - 10 * SS))
    canvas.alpha_composite(clip_to_frame(layer))
    rising_sparks(canvas, (deck[0] + 6 * SS, deck[1] - 30 * SS), 30 * SS, RADIX_GREEN, count=3)
    wrench_badge(canvas, (148 * SS, 138 * SS), 26 * SS, (255, 255, 255, 255))
    return canvas


def option_c():
    """Green hex, the cell from higher up (more of the core), rising sparks, repair-cross badge."""
    canvas = hex_plate("green")
    glow_under(canvas, (90 * SS, 100 * SS), 56 * SS, RADIX_GREEN, 0.5)
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    place(layer, load_cell("high"), 128 * SS, (84 * SS, 96 * SS))
    canvas.alpha_composite(clip_to_frame(layer))
    rising_sparks(canvas, (86 * SS, 46 * SS), 44 * SS, RADIX_GREEN, count=4)
    repair_cross_badge(canvas, (146 * SS, 136 * SS), 32 * SS, (255, 255, 255, 255))
    return canvas


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    options = {"A": option_a, "B": option_b, "C": option_c}
    previews = []
    for key, build in options.items():
        image = build()
        final = image.resize((SIZE, SIZE), Image.LANCZOS)
        final.save(OUT / f"T_TechIcon_FieldKitRadixRepairCell_{key}.png")
        preview = image.resize((540, 540), Image.LANCZOS)
        preview.save(OUT / f"T_TechIcon_FieldKitRadixRepairCell_{key}_540.png")
        previews.append((key, preview, final))
    sheet = Image.new("RGBA", (3 * 560 + 20, 820), (38, 38, 40, 255))
    draw = ImageDraw.Draw(sheet)
    for index, (key, preview, final) in enumerate(previews):
        x = 20 + index * 560
        sheet.alpha_composite(preview, (x, 40))
        sheet.alpha_composite(final, (x + 40, 600))
        sheet.alpha_composite(final.resize((72, 72), Image.LANCZOS), (x + 260, 650))
        draw.text((x + 4, 10), f"Option {key}", fill=(235, 235, 235, 255))
    sheet.save(OUT / "RepairCell_Pick.png")
    print("wrote", OUT)


main()
