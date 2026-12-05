"""Composes the Electric Turret Drive field kit research icon in the tech-icon look (180 px neon hex, a cut-out
in-game render of the unit, a small badge). Three options, A/B/C, plus a pick sheet.

Unit renders come from Saved/ClaudeExports/TechIcons/ue_render_unit.py (real game Blueprints captured in UE):
renders/<Name>_color.png + <Name>_mask.png.

    python compose_electric_drive_icon.py [out_dir]
Writes out_dir/T_TechIcon_FieldKitElectricTurretDrive_<A|B|C>.png (180 px), _<X>_540.png previews and
ElectricDrive_Pick.png.
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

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

# Pz III J render (1024 px): turret ring centre and half axes of its ellipse on screen.
TURRET_CENTRE = (512.0, 478.0)
TURRET_AXES = (128.0, 70.0)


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


def ellipse_points(centre, axes, start_deg, end_deg, steps=90):
    return [(centre[0] + axes[0] * math.cos(math.radians(a)), centre[1] + axes[1] * math.sin(math.radians(a)))
            for a in [start_deg + (end_deg - start_deg) * i / steps for i in range(steps + 1)]]


def arrow_arc(layer, centre, axes, start_deg, end_deg, width, colour):
    """A traverse arrow: tapering arc with a head at end_deg, drawn in the style of the track-improvement icon."""
    draw = ImageDraw.Draw(layer)
    points = ellipse_points(centre, axes, start_deg, end_deg)
    for i in range(len(points) - 1):
        w = width * (0.35 + 0.65 * i / (len(points) - 1))
        draw.line([points[i], points[i + 1]], fill=colour, width=max(1, int(w)))
    (x1, y1), (x0, y0) = points[-1], points[-4]
    angle = math.atan2(y1 - y0, x1 - x0)
    head = width * 2.6
    tip = (x1 + math.cos(angle) * head, y1 + math.sin(angle) * head)
    side = (math.cos(angle + math.pi / 2) * head * 0.62, math.sin(angle + math.pi / 2) * head * 0.62)
    draw.polygon([tip, (x1 + side[0], y1 + side[1]), (x1 - side[0], y1 - side[1])], fill=colour)


def outlined(layer, outline=(10, 14, 20, 255), radius=2):
    """Dark outline under white glyphs, like the existing badges."""
    alpha = layer.getchannel("A").filter(ImageFilter.MaxFilter(radius * 2 * SS + 1))
    base = Image.new("RGBA", layer.size, outline)
    base.putalpha(alpha)
    base.alpha_composite(layer)
    return base


def lightning(draw, start, end, segments, jitter, width, colour, rng):
    points = [start]
    for i in range(1, segments):
        t = i / segments
        x = start[0] + (end[0] - start[0]) * t + rng.uniform(-jitter, jitter)
        y = start[1] + (end[1] - start[1]) * t + rng.uniform(-jitter, jitter)
        points.append((x, y))
    points.append(end)
    draw.line(points, fill=colour, width=int(width), joint="curve")


def bolt_badge(canvas, at, size, colour):
    """Lightning-bolt badge (bottom right), white-outlined like the DMG / shield badges."""
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    x, y = at
    s = size
    bolt = [(x + 0.18 * s, y - 0.5 * s), (x - 0.30 * s, y + 0.08 * s), (x - 0.02 * s, y + 0.08 * s),
            (x - 0.20 * s, y + 0.5 * s), (x + 0.32 * s, y - 0.12 * s), (x + 0.03 * s, y - 0.12 * s)]
    ImageDraw.Draw(layer).polygon(bolt, fill=colour)
    glow = layer.getchannel("A").filter(ImageFilter.GaussianBlur(4 * SS))
    halo = Image.new("RGBA", canvas.size, colour[:3] + (0,))
    halo.putalpha(glow.point(lambda v: int(v * 0.7)))
    canvas.alpha_composite(halo)
    canvas.alpha_composite(outlined(layer))


def electric_ring(canvas, centre, axes, colour, seed, arcs=7):
    """Radixite arcs crackling along the turret ring."""
    rng = random.Random(seed)
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    for arc in range(arcs):
        start_deg = arc * 360.0 / arcs + rng.uniform(-12, 12)
        span = rng.uniform(28, 44)
        points = ellipse_points(centre, (axes[0] * rng.uniform(0.98, 1.06), axes[1] * rng.uniform(0.98, 1.08)),
                                start_deg, start_deg + span, steps=4)
        for i in range(len(points) - 1):
            lightning(draw, points[i], points[i + 1], 3, 3 * SS, 1.2 * SS, colour + (255,), rng)
    glow = layer.getchannel("A").filter(ImageFilter.GaussianBlur(5 * SS))
    halo = Image.new("RGBA", canvas.size, colour + (0,))
    halo.putalpha(glow.point(lambda v: min(255, int(v * 2.4))))
    canvas.alpha_composite(halo)
    core = layer.copy()
    core.putalpha(layer.getchannel("A"))
    white = Image.new("RGBA", canvas.size, (235, 255, 240, 0))
    white.putalpha(layer.getchannel("A").filter(ImageFilter.MinFilter(3)))
    canvas.alpha_composite(core)
    canvas.alpha_composite(white)


def traverse_arrows(canvas, centre, axes, colour=(255, 255, 255, 255), width=4.2):
    """Two arrows chasing round the turret: the back half behind the hull would hide, so draw the front arcs."""
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    arrow_arc(layer, centre, axes, 20, 150, width * SS, colour)
    arrow_arc(layer, centre, axes, 200, 330, width * SS, colour)
    canvas.alpha_composite(outlined(layer, radius=1))


def clip_to_frame(image):
    """Keeps everything inside the outer hex (the unit may cover the neon line, not the corners)."""
    alpha = ImageChops.multiply(image.getchannel("A"), hex_mask(-2.0))
    image.putalpha(alpha)
    return image


def option_a():
    """Blue hex, Pz III J, white traverse arrows round the turret, yellow-white bolt badge."""
    canvas = hex_plate("blue")
    unit_layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    to_canvas, scale = place_unit(unit_layer, load_unit("PzIII_J"), 138 * SS, (88 * SS, 94 * SS))
    canvas.alpha_composite(clip_to_frame(unit_layer))
    centre = to_canvas(TURRET_CENTRE)
    traverse_arrows(canvas, centre, (TURRET_AXES[0] * scale * 1.25, TURRET_AXES[1] * scale * 1.25))
    bolt_badge(canvas, (148 * SS, 138 * SS), 30 * SS, (255, 226, 92, 255))
    return canvas


def option_b():
    """Green radixite hex, Pz III J, green electric arcs round the turret ring, white traverse arrows badge."""
    canvas = hex_plate("green")
    unit_layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    to_canvas, scale = place_unit(unit_layer, load_unit("PzIII_J"), 138 * SS, (88 * SS, 94 * SS))
    canvas.alpha_composite(clip_to_frame(unit_layer))
    centre = to_canvas(TURRET_CENTRE)
    electric_ring(canvas, centre, (TURRET_AXES[0] * scale, TURRET_AXES[1] * scale), (60, 255, 120), seed=7)
    badge = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    badge_centre = (146 * SS, 140 * SS)
    arrow_arc(badge, badge_centre, (13 * SS, 13 * SS), 200, 470, 3.2 * SS, (120, 255, 150, 255))
    canvas.alpha_composite(outlined(badge))
    return canvas


def option_c():
    """Blue hex, Pz III J, radixite arcs on the ring AND traverse arrows; bolt badge in radixite green."""
    canvas = hex_plate("blue")
    unit_layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    to_canvas, scale = place_unit(unit_layer, load_unit("PzIII_J"), 142 * SS, (87 * SS, 95 * SS))
    canvas.alpha_composite(clip_to_frame(unit_layer))
    centre = to_canvas(TURRET_CENTRE)
    electric_ring(canvas, centre, (TURRET_AXES[0] * scale * 0.95, TURRET_AXES[1] * scale * 0.95), (60, 255, 120),
                  seed=3, arcs=5)
    traverse_arrows(canvas, centre, (TURRET_AXES[0] * scale * 1.3, TURRET_AXES[1] * scale * 1.3), width=3.6)
    bolt_badge(canvas, (148 * SS, 138 * SS), 28 * SS, (90, 255, 140, 255))
    return canvas


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    options = {"A": option_a, "B": option_b, "C": option_c}
    previews = []
    for key, build in options.items():
        image = build()
        final = image.resize((SIZE, SIZE), Image.LANCZOS)
        final.save(OUT / f"T_TechIcon_FieldKitElectricTurretDrive_{key}.png")
        preview = image.resize((540, 540), Image.LANCZOS)
        preview.save(OUT / f"T_TechIcon_FieldKitElectricTurretDrive_{key}_540.png")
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
    sheet.save(OUT / "ElectricDrive_Pick.png")
    print("wrote", OUT)


main()
