"""Composes the Radix Fuel Injection research icon (T_TechIcon_FieldKitRadixFuelInjection) in the tech-icon look:
180 px neon hex, a cut-out Blender PBR render of real game props (engine-deck muffler + FieldSupply fuel jerrycan,
radixite-green exhaust glow, radix_fuel_tech_icon.py), a small speed badge. Options A/B/C plus a pick sheet that also
shows the ability icon options (behaviour hex, pbr_beh_compose.py).

    python compose_radix_fuel_icon.py <render_dir> <beh_dir> [out_dir]
render_dir holds RadixFuelTech_<A|B|C>.png (RGBA renders); beh_dir holds RadixFuelInjection_<X>_180.png and
preview/RadixFuelInjection_<X>_540.png. Writes out_dir/T_TechIcon_FieldKitRadixFuelInjection_<X>.png (180 px),
_<X>_540.png previews and RadixFuel_Pick.png.
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

RENDERS = Path(sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RadixFuelIcons/renders")
BEH = Path(sys.argv[2] if len(sys.argv) > 2 else "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RadixFuelIcons/beh")
OUT = Path(sys.argv[3] if len(sys.argv) > 3 else "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RadixFuelIcons/tech")
ICON = "T_TechIcon_FieldKitRadixFuelInjection"
EXISTING_ABILITY_ICON = Path("D:/UE5Projects/RTS_Survival/Source/Tools/BarrageIcons/BehIcons/T_Beh_EngineOverclocking.png")
SIZE = 180
SS = 4
CANVAS = SIZE * SS

# Hex measured from the existing T_Ger_Tech_* icons (180 px): pointy left/right, flat top/bottom.
HEX_OUTER = [(2, 90), (47, 10), (133, 10), (178, 90), (133, 170), (47, 170)]
HEX_INSET = 9

PALETTES = {
    # line core, line glow, fill centre, fill edge
    "green": ((170, 255, 185), (0, 210, 80), (20, 110, 52), (4, 52, 24)),
    # The speed techs' frame (yellow hex with >> chevrons).
    "yellow": ((255, 246, 170), (245, 200, 0), (120, 96, 12), (58, 44, 4)),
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
    fill = Image.new("RGBA", (CANVAS, CANVAS))
    pixels = fill.load()
    half = CANVAS / 2
    for y in range(CANVAS):
        for x in range(CANVAS):
            t = min(1.0, math.hypot(x - half, y - half) / (half * 0.95)) ** 2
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


def load_render(name):
    render = Image.open(RENDERS / f"{name}.png").convert("RGBA")
    # Drop the faint shadow-catcher haze so the bbox is the props, keep the soft shadow under them.
    alpha = render.getchannel("A").point(lambda v: 0 if v < 6 else v)
    render.putalpha(alpha)
    return render


def place(canvas, render, box_width, centre):
    # Size by the props, not the soft shadow around them.
    left, top, right, bottom = render.getchannel("A").point(lambda v: 255 if v > 90 else 0).getbbox()
    scale = box_width / (right - left)
    resized = render.resize((int(render.width * scale), int(render.height * scale)), Image.LANCZOS)
    offset = (int(centre[0] - (left + right) / 2 * scale), int(centre[1] - (top + bottom) / 2 * scale))
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    # paste (unlike alpha_composite) accepts negative offsets; the layer is empty, so the mask is the blend.
    layer.paste(resized, offset, resized)
    # The props may cover the neon line but not leave the outer hex.
    layer.putalpha(ImageChops.multiply(layer.getchannel("A"), hex_mask(-2.0)))
    canvas.alpha_composite(layer)


def outlined(layer, outline=(10, 14, 20, 255), radius=2):
    alpha = layer.getchannel("A").filter(ImageFilter.MaxFilter(radius * 2 * SS + 1))
    base = Image.new("RGBA", layer.size, outline)
    base.putalpha(alpha)
    base.alpha_composite(layer)
    return base


def chevron_badge(canvas, at, size, colour):
    """Two forward chevrons (>>), the speed techs' badge, outlined white-on-dark like the other badges."""
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    x, y = at
    for shift in (-0.32, 0.18):
        cx = x + shift * size
        draw.polygon([(cx - 0.22 * size, y - 0.42 * size), (cx + 0.1 * size, y - 0.42 * size),
                      (cx + 0.38 * size, y), (cx + 0.1 * size, y + 0.42 * size),
                      (cx - 0.22 * size, y + 0.42 * size), (cx + 0.06 * size, y)], fill=colour)
    glow = layer.getchannel("A").filter(ImageFilter.GaussianBlur(4 * SS))
    halo = Image.new("RGBA", canvas.size, colour[:3] + (0,))
    halo.putalpha(glow.point(lambda v: int(v * 0.7)))
    canvas.alpha_composite(halo)
    canvas.alpha_composite(outlined(layer))


def option(render_name, palette, badge_colour):
    canvas = hex_plate(palette)
    place(canvas, load_render(render_name), 160 * SS, (90 * SS, 92 * SS))
    if badge_colour is not None:
        chevron_badge(canvas, (146 * SS, 140 * SS), 30 * SS, badge_colour)
    return canvas


OPTIONS = {
    "A": lambda: option("RadixFuelTech_A", "green", None),
    "B": lambda: option("RadixFuelTech_B", "green", (255, 236, 120, 255)),
    "C": lambda: option("RadixFuelTech_C", "yellow", (110, 255, 140, 255)),
}


def label(draw, xy, text):
    draw.text(xy, text, fill=(235, 235, 235, 255))


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    tech = []
    for key, build in OPTIONS.items():
        if not (RENDERS / f"RadixFuelTech_{key}.png").exists():
            continue
        image = build()
        final = image.resize((SIZE, SIZE), Image.LANCZOS)
        final.save(OUT / f"{ICON}_{key}.png")
        preview = image.resize((540, 540), Image.LANCZOS)
        preview.save(OUT / f"{ICON}_{key}_540.png")
        tech.append((f"Tech {key}", preview, final))
    ability = [("Ability A (existing, unchanged)", Image.open(EXISTING_ABILITY_ICON).convert("RGBA"))]
    for key, text in (("A", "Ability B (same gauge, green hex)"), ("B", "Ability C (green zone, green hex)")):
        path = BEH / f"RadixFuelInjection_{key}_180.png"
        if path.exists():
            ability.append((text, Image.open(path).convert("RGBA")))
    columns = max(len(tech), len(ability))
    sheet = Image.new("RGBA", (columns * 560 + 20, 820 + 330), (38, 38, 40, 255))
    draw = ImageDraw.Draw(sheet)
    label(draw, (20, 4), "Research icon (T_TechIcon_*): 540 / 180 / 72 px")
    for index, (text, preview, final) in enumerate(tech):
        x = 20 + index * 560
        label(draw, (x + 4, 24), text)
        sheet.alpha_composite(preview, (x, 44))
        sheet.alpha_composite(final, (x + 40, 600))
        sheet.alpha_composite(final.resize((72, 72), Image.LANCZOS), (x + 260, 650))
    label(draw, (20, 830), "Ability icon (T_Beh_*): 180 / 72 px")
    for index, (text, final) in enumerate(ability):
        x = 20 + index * 560
        label(draw, (x + 4, 850), text)
        sheet.alpha_composite(final, (x + 40, 880))
        sheet.alpha_composite(final.resize((72, 72), Image.LANCZOS), (x + 260, 930))
    sheet.save(OUT / "RadixFuel_Pick.png")
    print("wrote", OUT)


main()
