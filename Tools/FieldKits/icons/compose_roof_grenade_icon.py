"""Composes the Roof Grenade Launcher field kit research icon in the tech-icon look (180 px neon hex, a cut-out PBR
render, a small white-outlined badge). Three options, A/B/C, plus a pick sheet.

Renders: render_roof_grenade_icon.py (Cycles, pbr_icon_lib studio rig, real game meshes) in
Saved/FieldKits/RoofGrenade/IconRenders: RoofGrenade_<view>.png and RoofGrenade_<view>_points.json (muzzle pixel).

    python compose_roof_grenade_icon.py [out_dir]
Writes out_dir/T_TechIcon_FieldKitRoofGrenadeLauncher_<A|B|C>.png (180 px), _<X>_540.png previews and
RoofGrenade_Pick.png.
"""
import json
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

RENDERS = Path("D:/UE5Projects/RTS_Survival/Saved/FieldKits/RoofGrenade/IconRenders")
OUT = Path(sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RoofGrenade/Icons")
NAME = "T_TechIcon_FieldKitRoofGrenadeLauncher"
SIZE = 180
SS = 4
CANVAS = SIZE * SS

# Hex measured from the existing T_Ger_Tech_* icons (180 px): pointy left/right, flat top/bottom.
HEX_OUTER = [(2, 90), (47, 10), (133, 10), (178, 90), (133, 170), (47, 170)]
HEX_INSET = 9
PALETTES = {
    # line core, line glow, fill centre, fill edge
    "blue": ((150, 205, 255), (0, 132, 255), (18, 78, 140), (3, 40, 82)),
    "orange": ((255, 214, 160), (255, 110, 20), (128, 52, 16), (62, 20, 6)),
}
FIRE_HOT = (255, 236, 150)
FIRE_MID = (255, 140, 30)
FIRE_DEEP = (220, 60, 10)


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


def load_render(view):
    render = Image.open(RENDERS / f"RoofGrenade_{view}.png").convert("RGBA")
    points = json.loads((RENDERS / f"RoofGrenade_{view}_points.json").read_text(encoding="utf-8"))
    factor = render.width / points["res"]
    return render, {key: (value[0] * factor, value[1] * factor) for key, value in points.items() if key != "res"}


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
    return lambda p: (p[0] * scale + offset[0], p[1] * scale + offset[1])


def clip_to_frame(image):
    alpha = ImageChops.multiply(image.getchannel("A"), hex_mask(-2.0))
    image.putalpha(alpha)
    return image


def outlined(layer, outline=(10, 14, 20, 255), radius=2):
    """Dark outline under white glyphs, like the existing badges."""
    alpha = layer.getchannel("A").filter(ImageFilter.MaxFilter(radius * 2 * SS + 1))
    base = Image.new("RGBA", layer.size, outline)
    base.putalpha(alpha)
    base.alpha_composite(layer)
    return base


def glow(canvas, layer, colour, radius, strength=1.8):
    halo = Image.new("RGBA", canvas.size, colour + (0,))
    halo.putalpha(layer.getchannel("A").filter(ImageFilter.GaussianBlur(radius)).point(
        lambda v: min(255, int(v * strength))))
    canvas.alpha_composite(halo)


def quad(p0, p1, p2, t):
    return tuple((1 - t) ** 2 * p0[i] + 2 * (1 - t) * t * p1[i] + t * t * p2[i] for i in range(2))


def flame_arc(canvas, start, end, rise, width, grenade_at=1.0):
    """Lobbed incendiary grenade: a tapering fire trail from the muzzle along a parabola, ending in the grenade."""
    peak = ((start[0] + end[0]) / 2, min(start[1], end[1]) - rise)
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    steps = 60
    tail = 0.0
    for index in range(steps):
        t0 = tail + (grenade_at - tail) * index / steps
        t1 = tail + (grenade_at - tail) * (index + 1) / steps
        k = index / steps
        colour = tuple(int(FIRE_DEEP[c] * (1 - k) + FIRE_HOT[c] * k) for c in range(3))
        draw.line([quad(start, peak, end, t0), quad(start, peak, end, t1)],
                  fill=colour + (int(160 + 95 * k),), width=max(1, int(width * (0.45 + 0.55 * k))))
    head = quad(start, peak, end, grenade_at)
    radius = width * 0.95
    draw.ellipse([head[0] - radius, head[1] - radius, head[0] + radius, head[1] + radius], fill=FIRE_HOT + (255,))
    glow(canvas, layer, FIRE_MID, 4 * SS, 2.2)
    canvas.alpha_composite(layer)
    return head


def flame_shape(draw, base, height, half_width, lean, colour, sharpness=2.2):
    """One tongue of fire: a teardrop (round bottom, sharp tip) standing on base, its tip leaning sideways by lean."""
    x, y = base
    radius_y = height / 2.0
    centre_y = y - radius_y
    points = []
    for index in range(72):
        t = 2.0 * math.pi * index / 72
        px = math.sin(t) * abs(math.sin(t / 2.0)) ** sharpness
        py = -math.cos(t)  # -1 at the sharp tip (t = 0), 1 at the round bottom
        up = (1.0 - py) / 2.0
        points.append((x + px * half_width * 1.6 + lean * up * up, centre_y + py * radius_y))
    draw.polygon(points, fill=colour)


def fire_burst(canvas, centre, size, seed=3):
    """Burning ground where the grenade lands: a glowing pool with several fire tongues."""
    rng = random.Random(seed)
    pool = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    ImageDraw.Draw(pool).ellipse([centre[0] - size, centre[1] - size * 0.32, centre[0] + size,
                                  centre[1] + size * 0.32], fill=FIRE_DEEP + (200,))
    glow(canvas, pool, FIRE_MID, size * 0.5, 1.4)
    canvas.alpha_composite(pool.filter(ImageFilter.GaussianBlur(size * 0.12)))
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    tongues = [(-0.55, 0.55), (0.5, 0.6), (-0.2, 0.95), (0.18, 1.0), (0.0, 0.75)]
    for colour, shrink in ((FIRE_DEEP, 1.0), (FIRE_MID, 0.72), (FIRE_HOT, 0.42)):
        for offset, height in tongues:
            base = (centre[0] + offset * size, centre[1] + abs(offset) * size * 0.12)
            flame_shape(draw, base, size * 1.25 * height * shrink, size * 0.32 * (0.6 + 0.4 * shrink),
                        rng.uniform(-0.15, 0.15) * size, colour + (255,))
    glow(canvas, layer, FIRE_MID, 5 * SS, 1.6)
    canvas.alpha_composite(layer.filter(ImageFilter.GaussianBlur(0.8 * SS)))


def petal(draw, origin, direction, length, half_width, colour, back=0.18):
    """A pointed flame lobe from origin along direction: round just behind the muzzle, sharp at the far tip."""
    dx, dy = direction
    nx, ny = -dy, dx
    points = []
    for index in range(64):
        t = 2.0 * math.pi * index / 64
        along = (1.0 - math.cos(t)) / 2.0  # 0 at the back, 1 at the tip
        side = math.sin(t) * (1.0 - along) ** 0.55 * math.sqrt(max(0.0, along)) * 1.9
        distance = -back * length + along * length * (1.0 + back)
        points.append((origin[0] + dx * distance + nx * side * half_width,
                       origin[1] + dy * distance + ny * side * half_width))
    draw.polygon(points, fill=colour)


def muzzle_flash(canvas, muzzle, direction, size, seed=5):
    """Big launch flash: a forward fire cone, side jets, star rays, a white-hot core, sparks and a smoke puff."""
    rng = random.Random(seed)
    length = math.hypot(*direction)
    forward = (direction[0] / length, direction[1] / length)

    def rotated(angle):
        cos_a, sin_a = math.cos(angle), math.sin(angle)
        return forward[0] * cos_a - forward[1] * sin_a, forward[0] * sin_a + forward[1] * cos_a

    smoke = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    smoke_draw = ImageDraw.Draw(smoke)
    for index in range(7):
        distance = size * (0.55 + 0.16 * index)
        offset = rotated(rng.uniform(-0.35, 0.35))
        centre = (muzzle[0] + offset[0] * distance, muzzle[1] + offset[1] * distance - size * 0.05 * index)
        radius = size * (0.22 + 0.05 * index)
        grey = rng.randint(70, 105)
        smoke_draw.ellipse([centre[0] - radius, centre[1] - radius, centre[0] + radius, centre[1] + radius],
                           fill=(grey, grey - 4, grey - 10, 120))
    canvas.alpha_composite(smoke.filter(ImageFilter.GaussianBlur(size * 0.09)))

    rays = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    ray_draw = ImageDraw.Draw(rays)
    for index in range(14):
        angle = 2.0 * math.pi * index / 14 + rng.uniform(-0.12, 0.12)
        ray = rotated(angle)
        facing = (1.0 + math.cos(angle)) / 2.0  # 1 forward, 0 backward
        ray_length = size * (0.35 + 0.95 * facing ** 2) * rng.uniform(0.8, 1.1)
        petal(ray_draw, muzzle, ray, ray_length, size * 0.05, FIRE_HOT + (230,), back=0.0)
    glow(canvas, rays, FIRE_MID, 3 * SS, 1.4)
    canvas.alpha_composite(rays.filter(ImageFilter.GaussianBlur(0.6 * SS)))

    cone = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    cone_draw = ImageDraw.Draw(cone)
    # Ragged fire: several jittered tongues per colour layer, the longest straight ahead, short jets to the sides.
    tongues = [(0.0, 1.45, 0.2), (-0.2, 1.1, 0.13), (0.21, 1.15, 0.13), (-0.42, 0.85, 0.11), (0.44, 0.9, 0.11),
               (-0.75, 0.6, 0.09), (0.78, 0.55, 0.09), (-1.15, 0.36, 0.07), (1.15, 0.34, 0.07)]
    for colour, scale in ((FIRE_DEEP, 1.0), (FIRE_MID, 0.8), (FIRE_HOT, 0.56), ((255, 255, 240), 0.32)):
        for angle, tongue_length, tongue_width in tongues:
            jitter = rng.uniform(0.85, 1.12)
            petal(cone_draw, muzzle, rotated(angle + rng.uniform(-0.05, 0.05)), size * tongue_length * scale * jitter,
                  size * tongue_width * scale, colour + (255,), back=0.1)
    core_radius = size * 0.12
    cone_draw.ellipse([muzzle[0] - core_radius, muzzle[1] - core_radius, muzzle[0] + core_radius,
                       muzzle[1] + core_radius], fill=(255, 255, 245, 255))
    glow(canvas, cone, FIRE_MID, size * 0.35, 2.0)
    glow(canvas, cone, FIRE_HOT, size * 0.12, 1.6)
    canvas.alpha_composite(cone.filter(ImageFilter.GaussianBlur(0.7 * SS)))

    sparks = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    spark_draw = ImageDraw.Draw(sparks)
    for _ in range(16):
        spark = rotated(rng.uniform(-0.75, 0.75))
        distance = size * rng.uniform(0.7, 1.7)
        start = (muzzle[0] + spark[0] * distance, muzzle[1] + spark[1] * distance)
        tail = size * rng.uniform(0.06, 0.14)
        spark_draw.line([start, (start[0] - spark[0] * tail, start[1] - spark[1] * tail)], fill=FIRE_HOT + (255,),
                        width=max(1, int(0.9 * SS)))
    glow(canvas, sparks, FIRE_MID, 2 * SS, 1.5)
    canvas.alpha_composite(sparks)


def flame_badge(canvas, at, size):
    """White flame glyph with the dark outline of the existing badges."""
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    white = (255, 255, 255, 255)
    base_y = at[1] + size * 0.5
    flame_shape(draw, (at[0], base_y), size * 1.05, size * 0.36, size * 0.12, white)
    flame_shape(draw, (at[0] - size * 0.2, base_y - size * 0.02), size * 0.62, size * 0.2, -size * 0.2, white)
    # Hollow core like the usual fire glyph.
    flame_shape(draw, (at[0] + size * 0.02, base_y - size * 0.07), size * 0.42, size * 0.13, size * 0.04, (0, 0, 0, 0))
    canvas.alpha_composite(outlined(layer))


def scene(palette, view, box_width, centre, landing, rise, arc_width, burst_size, badge=True, grenade_at=0.82):
    canvas = hex_plate(palette)
    render, points = load_render(view)
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    fire_burst(layer, landing, burst_size)
    to_canvas = place(layer, render, box_width, centre)
    muzzle = to_canvas(points["muzzle"])
    flame_arc(layer, muzzle, landing, rise, arc_width, grenade_at)
    canvas.alpha_composite(clip_to_frame(layer))
    if badge:
        flame_badge(canvas, (149 * SS, 134 * SS), 24 * SS)
    return canvas


def option_a():
    """Orange hex, the whole Puma with the roof gunner; the grenade arcs into burning ground at the left."""
    return scene("orange", "vehicle", 150 * SS, (98 * SS, 92 * SS), (36 * SS, 126 * SS), 26 * SS, 2.6 * SS, 20 * SS)


def option_b():
    """Blue hex (like the other kit icons), turret close-up with the gunner; arc to burning ground."""
    return scene("blue", "closeup", 170 * SS, (100 * SS, 100 * SS), (34 * SS, 122 * SS), 24 * SS, 3.0 * SS, 19 * SS)


def option_c():
    """Orange hex, the gunner alone (big) firing; fire on the ground at the left, no badge."""
    return scene("orange", "gunner", 116 * SS, (112 * SS, 92 * SS), (32 * SS, 132 * SS), 22 * SS, 3.0 * SS, 18 * SS,
                 badge=True, grenade_at=0.7)


def option_d():
    """The owner's pick: B's turret close-up on the orange hex, no arc, a big launch flash at the muzzle."""
    canvas = hex_plate("orange")
    render, points = load_render("closeup")
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    to_canvas = place(layer, render, 170 * SS, (100 * SS, 100 * SS))
    # The launcher points left and slightly up in the close-up render.
    direction = (-1.0, -0.2)
    muzzle = to_canvas(points["muzzle"])
    # Start a little ahead of the muzzle so the launcher's tip stays visible.
    ahead = 1 * SS / math.hypot(*direction)
    muzzle_flash(layer, (muzzle[0] + direction[0] * ahead, muzzle[1] + direction[1] * ahead), direction, 36 * SS)
    canvas.alpha_composite(clip_to_frame(layer))
    flame_badge(canvas, (149 * SS, 134 * SS), 24 * SS)
    return canvas


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    options = {key: build for key, build in {"A": option_a, "B": option_b, "C": option_c, "D": option_d}.items()
               if len(sys.argv) < 3 or key in sys.argv[2]}
    if list(options) == ["D"]:
        image = option_d()
        image.resize((SIZE, SIZE), Image.LANCZOS).save(OUT / f"{NAME}_D.png")
        image.resize((540, 540), Image.LANCZOS).save(OUT / f"{NAME}_D_540.png")
        print("wrote", OUT / f"{NAME}_D.png")
        return
    previews = []
    for key, build in options.items():
        image = build()
        final = image.resize((SIZE, SIZE), Image.LANCZOS)
        final.save(OUT / f"{NAME}_{key}.png")
        preview = image.resize((540, 540), Image.LANCZOS)
        preview.save(OUT / f"{NAME}_{key}_540.png")
        previews.append((key, preview, final))
    sheet = Image.new("RGBA", (len(options) * 560 + 20, 820), (38, 38, 40, 255))
    draw = ImageDraw.Draw(sheet)
    for index, (key, preview, final) in enumerate(previews):
        x = 20 + index * 560
        sheet.alpha_composite(preview, (x, 40))
        sheet.alpha_composite(final, (x + 40, 600))
        sheet.alpha_composite(final.resize((72, 72), Image.LANCZOS), (x + 260, 650))
        draw.text((x + 4, 10), f"Option {key}", fill=(235, 235, 235, 255))
    sheet.save(OUT / "RoofGrenade_Pick.png")
    print("wrote", OUT)


main()
