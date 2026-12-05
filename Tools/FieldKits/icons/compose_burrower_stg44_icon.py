"""Composes the Burrower StG 44 field kit research icon in the tech-icon look (180 px neon hex, a cut-out in-game
render of the kit soldier, a small badge). Three options, A/B/C, plus a pick sheet.

Renders come from Source/Tools/FieldKits/icons/render_burrower_stg44.py (SK_BurrowerKumpel aiming SM_Weapon_MP44,
captured in UE with Saved/ClaudeExports/TechIcons/ue_render_unit.py): renders/Burrower_STG[_B]_color.png + _mask.png.
Helpers are copied from compose_electric_drive_icon.py so all kit icons share one plate.

    python compose_burrower_stg44_icon.py [out_dir]
Writes out_dir/T_TechIcon_FieldKitBurrowerStG44_<A|B|C>.png (180 px), _<X>_540.png previews and BurrowerStG44_Pick.png.
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

RENDERS = Path("D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/TechIcons/renders")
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
    # Radial fill, darker toward the rim, ~76 % opaque like the originals.
    fill = Image.new("RGBA", (CANVAS, CANVAS))
    pixels = fill.load()
    half = CANVAS / 2
    for y in range(0, CANVAS):
        for x in range(0, CANVAS):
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
    # The HDR pass alpha is a soft coverage value (dark paint reads ~20): treat anything above the background
    # noise as solid, with a one-pixel soft edge.
    mask = Image.open(RENDERS / f"{name}_mask.png").convert("L").resize(colour.size)
    mask = mask.point(lambda v: 0 if v < 2 else min(255, (v - 2) * 64)).filter(ImageFilter.GaussianBlur(0.7))
    # Same finish as the tech icons: a touch more contrast than the raw capture.
    colour = Image.eval(colour, lambda v: max(0, min(255, int((v - 110) * 1.18 + 118))))
    unit = colour.copy()
    unit.putalpha(mask)
    return unit


def place_unit(canvas, unit, box_width, centre):
    """Scales the unit so its mask bbox is box_width canvas px wide; returns the render->canvas transform."""
    left, top, right, bottom = unit.getbbox()
    scale = box_width / (right - left)
    resized = unit.resize((int(unit.width * scale), int(unit.height * scale)), Image.LANCZOS)
    bbox_centre = ((left + right) / 2 * scale, (top + bottom) / 2 * scale)
    offset = (int(centre[0] - bbox_centre[0]), int(centre[1] - bbox_centre[1]))
    shadow = Image.new("RGBA", resized.size, (0, 0, 0, 0))
    shadow.putalpha(resized.getchannel("A").filter(ImageFilter.GaussianBlur(6 * SS)).point(lambda v: int(v * 0.55)))
    canvas.alpha_composite(shadow, (offset[0] + 3 * SS, offset[1] + 5 * SS))
    canvas.alpha_composite(resized, offset)
    return lambda p: (p[0] * scale + offset[0], p[1] * scale + offset[1]), scale


def outlined(layer, outline=(10, 14, 20, 255), radius=2):
    """Dark outline under white glyphs, like the existing badges."""
    alpha = layer.getchannel("A").filter(ImageFilter.MaxFilter(radius * 2 * SS + 1))
    base = Image.new("RGBA", layer.size, outline)
    base.putalpha(alpha)
    base.alpha_composite(layer)
    return base


def clip_to_frame(image):
    """Keeps everything inside the outer hex (the unit may cover the neon line, not the corners)."""
    alpha = ImageChops.multiply(image.getchannel("A"), hex_mask(-2.0))
    image.putalpha(alpha)
    return image



FONT = "C:/Windows/Fonts/arialbd.ttf"


def plus_one_badge(canvas, at, height, colour):
    """'+1' badge (bottom right): one more man in the squad. White-outlined like the DMG / shield badges."""
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    font = ImageFont.truetype(FONT, int(height))
    draw = ImageDraw.Draw(layer)
    left, top, right, bottom = draw.textbbox((0, 0), "+1", font=font)
    draw.text((at[0] - (left + right) / 2, at[1] - (top + bottom) / 2), "+1", font=font, fill=colour)
    glow = layer.getchannel("A").filter(ImageFilter.GaussianBlur(4 * SS))
    halo = Image.new("RGBA", canvas.size, colour[:3] + (0,))
    halo.putalpha(glow.point(lambda v: int(v * 0.6)))
    canvas.alpha_composite(halo)
    canvas.alpha_composite(outlined(layer, radius=2))


def silhouette(unit, colour, strength):
    """A dimmed, tinted copy of a render: the squad mate standing behind the kit soldier."""
    tint = Image.new("RGB", unit.size, colour)
    dim = Image.blend(unit.convert("RGB"), tint, strength)
    dim = Image.eval(dim, lambda v: int(v * 0.75))
    dim.putalpha(unit.getchannel("A"))
    return dim


def option_a():
    """Blue hex, the aiming Burrower (StG 44 magazine in view), yellow '+1' badge (owner's pick, 2026-12-03)."""
    canvas = hex_plate("blue")
    unit_layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    place_unit(unit_layer, load_unit("Burrower_STG_B"), 92 * SS, (84 * SS, 90 * SS))
    canvas.alpha_composite(clip_to_frame(unit_layer))
    plus_one_badge(canvas, (140 * SS, 137 * SS), 46 * SS, (255, 226, 92, 255))
    return canvas


def option_b():
    """Green radixite hex, the aiming Burrower, radixite-green '+1' badge."""
    canvas = hex_plate("green")
    unit_layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    place_unit(unit_layer, load_unit("Burrower_STG_B"), 92 * SS, (84 * SS, 90 * SS))
    canvas.alpha_composite(clip_to_frame(unit_layer))
    plus_one_badge(canvas, (146 * SS, 140 * SS), 34 * SS, (120, 255, 150, 255))
    return canvas


def option_c():
    """Blue hex, a dimmed squad mate behind, the Burrower stepping in front of him, yellow '+1' badge."""
    canvas = hex_plate("blue")
    back = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    place_unit(back, silhouette(load_unit("Burrower_STG"), (40, 90, 160), 0.6), 74 * SS, (60 * SS, 86 * SS))
    canvas.alpha_composite(clip_to_frame(back))
    unit_layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    place_unit(unit_layer, load_unit("Burrower_STG_B"), 86 * SS, (102 * SS, 92 * SS))
    canvas.alpha_composite(clip_to_frame(unit_layer))
    plus_one_badge(canvas, (148 * SS, 142 * SS), 32 * SS, (255, 226, 92, 255))
    return canvas


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    options = {"A": option_a, "B": option_b, "C": option_c}
    previews = []
    for key, build in options.items():
        image = build()
        final = image.resize((SIZE, SIZE), Image.LANCZOS)
        final.save(OUT / f"T_TechIcon_FieldKitBurrowerStG44_{key}.png")
        preview = image.resize((540, 540), Image.LANCZOS)
        preview.save(OUT / f"T_TechIcon_FieldKitBurrowerStG44_{key}_540.png")
        previews.append((key, preview, final))
    # Pick sheet: 540 px preview, plus the 180 px and 72 px sizes, on the UI's dark grey.
    sheet = Image.new("RGBA", (3 * 560 + 20, 820), (38, 38, 40, 255))
    draw = ImageDraw.Draw(sheet)
    for index, (key, preview, final) in enumerate(previews):
        x = 20 + index * 560
        sheet.alpha_composite(preview, (x, 40))
        sheet.alpha_composite(final, (x + 40, 600))
        sheet.alpha_composite(final.resize((72, 72), Image.LANCZOS), (x + 260, 650))
        draw.text((x + 4, 10), f"Option {key}", fill=(235, 235, 235, 255))
    sheet.save(OUT / "BurrowerStG44_Pick.png")
    print("wrote", OUT)


main()
