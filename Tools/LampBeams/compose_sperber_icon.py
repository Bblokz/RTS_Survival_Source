"""Composes the Sperber Night Sight research icon in the field-kit icon look (180 px neon hex, cut-out in-game render,
small badge), reusing the helpers of Source/Tools/FieldKits/icons/compose_electric_drive_icon.py.
Input: Saved/ClaudeExports/TechIcons/renders/PantherG_Sperber_color.png + _mask.png (render_sperber_icon.py).
The beam is painted (see beam_glow): the rendered one is too faint at icon size.
    python compose_sperber_icon.py
Writes Source/Tools/FieldKits/icons/T_TechIcon_FieldKitSperberNightSight.png and a 540 px preview next to it.
"""
import math
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

HELPERS = Path("D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons/compose_electric_drive_icon.py")
exec(HELPERS.read_text().replace("\n\nmain()\n", "\n"))  # noqa: S102 - helpers only, without its main()

ICONS = Path("D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons")
NAME = "T_TechIcon_FieldKitSperberNightSight"
INFRARED = (255, 40, 16)
# Measured on renders/PantherG_Sperber_color.png (1024 px): lamp lens and the gun's screen direction.
LAMP_PX = (486, 356)
BEAM_DIRECTION = (0.76, 0.65)
BEAM_LENGTH_PX = 420
BEAM_START_HALF_WIDTH_PX = 8
BEAM_END_HALF_WIDTH_PX = 70
BEAM_SOFTNESS_PX = 6
BEAM_OPACITY = 0.8


def beam_glow(name):
    """A painted infrared cone from the lamp along the gun (render pixels): the real additive beam is faint under the
    studio lights and absent from the mask pass, so it would not read at 180 px."""
    size = Image.open(RENDERS / f"{name}_color.png").size
    lamp = (LAMP_PX[0], LAMP_PX[1])
    direction = (BEAM_DIRECTION[0] / math.hypot(*BEAM_DIRECTION), BEAM_DIRECTION[1] / math.hypot(*BEAM_DIRECTION))
    normal = (-direction[1], direction[0])
    far = (lamp[0] + direction[0] * BEAM_LENGTH_PX, lamp[1] + direction[1] * BEAM_LENGTH_PX)
    cone = Image.new("L", size, 0)
    ImageDraw.Draw(cone).polygon([
        (lamp[0] + normal[0] * BEAM_START_HALF_WIDTH_PX, lamp[1] + normal[1] * BEAM_START_HALF_WIDTH_PX),
        (far[0] + normal[0] * BEAM_END_HALF_WIDTH_PX, far[1] + normal[1] * BEAM_END_HALF_WIDTH_PX),
        (far[0] - normal[0] * BEAM_END_HALF_WIDTH_PX, far[1] - normal[1] * BEAM_END_HALF_WIDTH_PX),
        (lamp[0] - normal[0] * BEAM_START_HALF_WIDTH_PX, lamp[1] - normal[1] * BEAM_START_HALF_WIDTH_PX)], fill=255)
    # Brightest at the lamp, gone at the far end, like M_ZeissIRBeam.
    fade = Image.new("L", size, 0)
    pixels = fade.load()
    for y in range(size[1]):
        for x in range(size[0]):
            along = ((x - lamp[0]) * direction[0] + (y - lamp[1]) * direction[1]) / BEAM_LENGTH_PX
            pixels[x, y] = int(255 * max(0.0, 1.0 - along) ** 1.6) if along > 0 else 0
    alpha = ImageChops.multiply(cone, fade).filter(ImageFilter.GaussianBlur(BEAM_SOFTNESS_PX))
    alpha = alpha.point(lambda v: int(v * BEAM_OPACITY))
    layer = Image.new("RGBA", size, INFRARED + (0,))
    layer.putalpha(alpha)
    return layer


def load_unit_by_alpha(name):
    """Like load_unit, but the cut-out comes from the mask pass's alpha (0 on the unit): its colour channels also
    carry the additive beam, which load_unit would keep as a dark band."""
    colour = Image.open(RENDERS / f"{name}_color.png").convert("RGB")
    coverage = ImageChops.invert(Image.open(RENDERS / f"{name}_mask.png").convert("RGBA").getchannel("A"))
    coverage = coverage.resize(colour.size).filter(ImageFilter.GaussianBlur(0.7))
    colour = Image.eval(colour, lambda v: max(0, min(255, int((v - 110) * 1.18 + 118))))
    unit = colour.copy()
    unit.putalpha(coverage)
    return unit


def lamp_badge(canvas, at, size):
    """Red lamp disc with three short rays, outlined like the other badges."""
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    x, y = at
    radius = size * 0.32
    draw.ellipse((x - radius, y - radius, x + radius, y + radius), fill=INFRARED + (255,))
    draw.ellipse((x - radius * 0.5, y - radius * 0.5, x + radius * 0.5, y + radius * 0.5), fill=(255, 190, 170, 255))
    for dy in (-0.42, 0.0, 0.42):
        draw.line([(x + radius * 1.25, y + dy * size * 0.6), (x + size * 0.62, y + dy * size * 0.95)],
                  fill=INFRARED + (255,), width=int(size * 0.1))
    halo = Image.new("RGBA", canvas.size, INFRARED + (0,))
    halo.putalpha(layer.getchannel("A").filter(ImageFilter.GaussianBlur(4 * SS)).point(lambda v: int(v * 0.8)))
    canvas.alpha_composite(halo)
    canvas.alpha_composite(outlined(layer))


def build():
    canvas = hex_plate("blue")
    unit_layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    unit = load_unit_by_alpha("PantherG_Sperber")
    left, top, right, bottom = unit.getbbox()
    box_width = 140 * SS
    centre = (88 * SS, 94 * SS)
    place_unit(unit_layer, unit, box_width, centre)
    # Same transform as place_unit, for the beam glow.
    scale = box_width / (right - left)
    glow = beam_glow("PantherG_Sperber").resize((int(unit.width * scale), int(unit.height * scale)), Image.LANCZOS)
    offset = (int(centre[0] - (left + right) / 2 * scale), int(centre[1] - (top + bottom) / 2 * scale))
    glow_layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    glow_layer.alpha_composite(glow, offset)
    canvas.alpha_composite(clip_to_frame(unit_layer))
    canvas.alpha_composite(clip_to_frame(glow_layer))
    lamp_badge(canvas, (146 * SS, 140 * SS), 30 * SS)
    return canvas


def main():
    image = build()
    image.resize((SIZE, SIZE), Image.LANCZOS).save(ICONS / f"{NAME}.png")
    image.resize((540, 540), Image.LANCZOS).save(ICONS / f"{NAME}_540.png")
    print("wrote", ICONS / f"{NAME}.png")


main()
