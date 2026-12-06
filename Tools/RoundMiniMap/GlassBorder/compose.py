"""Composites the UE renders of the round glass (render_previews.py) over the real 2160p HUD plate + a round map.

The glass pixels are real UE renders (preview twins of the shipping masters, same HLSL); only the plate, map content,
units, camera frame and the zoom knob come from the concept-A software renderer (Docs/Concepts/RoundMiniMap/_build).
Slate gamma-encodes UI material output and blends in display space, so the glass colour is sRGB-encoded first and then
alpha-blended over the 8-bit background.

python compose.py            -> GlassBorder_V1..V3.png + GlassBorder_Overview.png (+ debug sheets in renders/)
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = "D:/UE5Projects/RTS_Survival"
sys.path.insert(0, PROJECT + "/Docs/Concepts/RoundMiniMap/_build")
import mm_lib as L  # noqa: E402

RENDERS = os.path.join(HERE, "renders")
OUT = PROJECT + "/Docs/Concepts/RoundMiniMap/GlassBorder"
os.makedirs(OUT, exist_ok=True)

HALF = 240                    # widget half-size at 4K
CX, CY = 346, 272             # widget centre (pixel-edge coordinates) on the 620x760 plate capture
X0, Y0 = CX - HALF, CY - HALF
ANGLE = 28.0
ZOOM = 2.0
CROP_H = 560                  # rows of the plate shown (map + knob, above the resource row)

VERSIONS = {
    "V1": ("V1  Klarglas: clear thin lens rim",
           ["A thin clear lens rim: crisp hairline highlight on the outer edge (brightest top left), the inner",
            "edge catching light on the far side, cool neutral fresnel tint, frost + scratches on the ring.",
            "Derived from M_UI_MiniMapGlass (today's minimap glass: rim, lip, streak, frost, scratch maths",
            "bent from the rounded square into a ring). Pane: near-invisible glass, top-left crescent + streak."]),
    "V2": ("V2  Prismenring: thick bevelled glass ring",
           ["A rounded glass tube: strong specular glint on the lit top left, a sharp rim reflection and a",
            "focused bounce on the bottom-right inner slope, dark outlines at both edges. Light spills from",
            "both sides. Derived from M_UI_GlassResourceIcon (the glass domes right under the minimap):",
            "dome lighting, rimReflect, bounce and bezel outlines. Pane: the dome's cap crescent, turned to the light."]),
    "V3": ("V3  Rauchglas: smoked frosted ring, warm side light",
           ["Smoked brown-grey frosted glass with a satin sheen, dust specks and scratches; a warm lamp glow",
            "inside the ring on the left that spills amber light over the map edge. Derived from",
            "M_UI_GlassPane / M_InfoTakeover_GlassOverArt (hairline rim, edge shadow, dust, scratches).",
            "Pane: faint smoke haze towards the rim, dust and scratches, weak streak."]),
}

H, W = L.H, L.W


# ------------------------------------------------------------------------------------------------- inputs

def load_render(key, res, inner):
    def one(ch):
        name = "%s_%d_%.3f_c%d.bin" % (key, res, inner, ch)
        a = np.fromfile(os.path.join(RENDERS, name), np.float32)
        return a.reshape(res, res, 3)
    rgb = one(0)
    alpha = np.clip(one(1)[..., 0], 0, 1)
    return rgb, alpha


def srgb(lin):
    lin = np.clip(lin, 0, 1)
    return np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.power(lin, 1 / 2.4) - 0.055) * 255.0


def over_at(dst, rgb_lin, alpha, x0, y0):
    out = dst.copy()
    h, w = alpha.shape
    region = out[y0:y0 + h, x0:x0 + w]
    a = alpha[..., None]
    out[y0:y0 + h, x0:x0 + w] = region * (1 - a) + srgb(rgb_lin) * a
    return out


# ------------------------------------------------------------------------------------------------- background

def map_background(inner):
    """Plate with the round map clipped at InnerRadius (the contract: the map disc is r < InnerRadius)."""
    img = L.load_plate()
    img, orig = L.clear_map_area(img)
    rad = inner * HALF
    # mm_lib measures from pixel indices; the material from pixel edges: shift by half a pixel
    mcx, mcy = CX - 0.5, CY - 0.5
    s = 2 * rad * ZOOM
    lo = rad / s
    centre = (min(max(L.CAMERA_UV[0], lo), 1 - lo), min(max(L.CAMERA_UV[1], lo), 1 - lo))
    view = L.MapView(mcx, mcy, centre, s, ANGLE)
    content = L.render_map(view, beyond="hatch")
    clip = L.disc_mask(mcx, mcy, rad)
    content, _ = L.draw_units(content, view, mcx, mcy, rad)
    content = L.draw_camera_frame(content, view, s, clip)
    img = img * (1 - clip[..., None]) + content * clip[..., None]
    sx, sy, r = L.MAP_BUTTON_SRC
    img = L.paste_patch(img, orig, sx, sy, 555, 66, r)
    return img


def knob_layer():
    """Concept-A zoom knob as an RGBA layer (drawn over the glass), solved from a black and a white backdrop."""
    kx, ky = L.at_angle(CX - 0.5, CY - 0.5, 262, 135)
    kx, ky = int(kx), int(ky)
    za = 40 + (ZOOM - 1) * 40

    def draw(bg):
        img = np.full((H, W, 3), bg, np.float32)
        stops = {1: 40, 2: 80, 3: 120, 4: 160}
        sc = L.lines_mask(L.tick_segments(kx, ky, 50, 58, list(stops.values())), 2.4)
        sc = np.maximum(sc, L.lines_mask(L.tick_segments(kx, ky, 50, 54, [a + 20 for a in (40, 80, 120)]), 1.4))
        img = L.over(img, L.CREAM * 0.85, sc * 0.9)
        for z, a in stops.items():
            img = L.engraved_plate_text(img, str(z), 21, *L.at_angle(kx, ky, 70, a))
        return L.lobed_knob(img, kx, ky, 46, lobes=8, depth=0.14, rot=za * 0.7, height=22, index_ang=za)

    black, white = draw(0.0), draw(255.0)
    alpha = np.clip(1 - (white - black).mean(2) / 255.0, 0, 1)
    rgb = np.where(alpha[..., None] > 1e-3, black / np.maximum(alpha[..., None], 1e-3), 0)
    return rgb, alpha


def layer_over(dst, rgb, alpha):
    a = alpha[..., None]
    return dst * (1 - a) + rgb * a


def downsample(arr, factor=2):
    h, w = arr.shape[:2]
    return arr[:h // factor * factor, :w // factor * factor].reshape(h // factor, factor, w // factor, factor,
                                                                      *arr.shape[2:]).mean((1, 3))


# ------------------------------------------------------------------------------------------------- views

def in_place(ver, inner=0.925, knob=None, bg4k=None):
    """4K view (620 x CROP_H) and 1080p true-size view (310 x CROP_H/2)."""
    bg = bg4k if bg4k is not None else map_background(inner)
    pane_rgb, pane_a = load_render("Pane_" + ver, 480, inner)
    bord_rgb, bord_a = load_render("Border_" + ver, 480, inner)
    big = over_at(bg, pane_rgb, pane_a, X0, Y0)
    big = over_at(big, bord_rgb, bord_a, X0, Y0)
    small_bg = downsample(bg)
    p2_rgb, p2_a = load_render("Pane_" + ver, 240, inner)
    b2_rgb, b2_a = load_render("Border_" + ver, 240, inner)
    small = over_at(small_bg, p2_rgb, p2_a, X0 // 2, Y0 // 2)
    small = over_at(small, b2_rgb, b2_a, X0 // 2, Y0 // 2)
    if knob is not None:
        big = layer_over(big, *knob)
        small = layer_over(small, downsample(knob[0]), downsample(knob[1]))
    return big[:CROP_H], small[:CROP_H // 2]


def to_img(a):
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


def zoom_crop(small, x, y, size=44, k=4):
    c = to_img(small).crop((x, y, x + size, y + size))
    return c.resize((size * k, size * k), Image.NEAREST)


def ring_point(angle_deg, half=HALF // 2, cx=CX / 2, cy=CY / 2, inner=0.925):
    a = math.radians(angle_deg)
    rr = half * (inner + 1) / 2
    return int(cx + rr * math.sin(a)), int(cy - rr * math.cos(a))


def sheet(ver, big, small, out_path):
    title, desc = VERSIONS[ver]
    head = 175
    wb, hb = big.shape[1], big.shape[0]
    ws, hs = small.shape[1], small.shape[0]
    zw = 176
    sheet_w = 20 + wb + 24 + max(ws, 2 * zw + 12) + 20
    sheet_h = head + 22 + hb + 20
    img = Image.new("RGB", (sheet_w, sheet_h), (22, 23, 25))
    d = ImageDraw.Draw(img)
    d.text((22, 16), title, fill=(230, 220, 190), font=L.font(34))
    for i, t in enumerate(desc):
        d.text((24, 64 + i * 24), t, fill=(196, 196, 190), font=L.font(17, L.FONT_MONO))
    d.text((20, head - 2), "4K HUD scale (in place, 1:1)", fill=(196, 196, 190), font=L.font(17, L.FONT_MONO))
    img.paste(to_img(big), (20, head + 22))
    x = 20 + wb + 24
    d.text((x, head - 2), "1080p true size", fill=(196, 196, 190), font=L.font(17, L.FONT_MONO))
    img.paste(to_img(small), (x, head + 22))
    zy = head + 22 + hs + 14
    d.text((x, zy), "1080p ring, 4x nearest", fill=(196, 196, 190), font=L.font(17, L.FONT_MONO))
    for i, ang in enumerate((-45, 165)):
        px, py = ring_point(ang)
        img.paste(zoom_crop(small, px - 22, py - 22), (x + i * (zw + 12), zy + 24))
    d.text((x, zy + 24 + zw + 4), "top left         bottom", fill=(150, 150, 145), font=L.font(15, L.FONT_MONO))
    img.save(out_path)
    return img


def overview(tiles, out_path):
    tw, th = tiles[0][1].shape[1], tiles[0][1].shape[0]
    gap = 18
    img = Image.new("RGB", (gap + len(tiles) * (tw + gap), th + 96), (22, 23, 25))
    d = ImageDraw.Draw(img)
    for i, (title, arr) in enumerate(tiles):
        x = gap + i * (tw + gap)
        d.text((x, 14), title, fill=(230, 220, 190), font=L.font(22))
        img.paste(to_img(arr), (x, 50))
    d.text((gap, th + 62), "1080p true size, camera turned 28 deg, zoom 2x. Glass = UE renders of the materials.",
           fill=(170, 170, 165), font=L.font(16, L.FONT_MONO))
    img.save(out_path)


def debug_inner_radius(knob):
    """Each version at InnerRadius 0.88 / 0.925 / 0.95, 1080p, for checking the runtime parameter."""
    rows = []
    for ver in VERSIONS:
        row = []
        for inner in (0.88, 0.925, 0.95):
            _, small = in_place(ver, inner, None)
            row.append(small[:290])
        rows.append(np.concatenate(row, 1))
    to_img(np.concatenate(rows, 0)).save(os.path.join(RENDERS, "debug_inner_radius.png"))


def main():
    knob = knob_layer()
    bg = map_background(0.925)
    tiles = []
    for ver in VERSIONS:
        big, small = in_place(ver, 0.925, knob, bg)
        sheet(ver, big, small, os.path.join(OUT, "GlassBorder_%s.png" % ver))
        tiles.append((VERSIONS[ver][0].split(":")[0], small))
        print("wrote", ver)
    overview(tiles, os.path.join(OUT, "GlassBorder_Overview.png"))
    if "--debug" in sys.argv:
        debug_inner_radius(knob)


if __name__ == "__main__":
    main()
