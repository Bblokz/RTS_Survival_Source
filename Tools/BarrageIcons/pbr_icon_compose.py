"""Puts a pbr_icon_lib render into the red action-button hex and writes the game textures.

The hex is rebuilt procedurally from the rim measured on the old T_AimAbility_* icons (red outer glow, pale pink
line, dark band, thin red line, translucent dark-red fill), so it is sharp at any size. Only the metal of the rounds
may cross the rim (the D2 "breakout"); the crosshair, plumes and shadows are clipped to the inner hex.
The cancel cross is the old tool's cross (compose_barrage_icons.py cancel_cross), drawn at high resolution.

Usage: python pbr_icon_compose.py <render_dir> <out_dir> <IconName> [<IconName> ...]
Reads <render_dir>/<IconName>.png and designs/<IconName>.json (optional placement config, keys below).
Writes <out_dir>/T_AimAbility_<IconName>.png and T_Cancel_AimAbility_<IconName>.png (180 px, the game size)
plus preview/<IconName>_540.png and preview/<IconName>_Cancel_540.png.

Config keys (all optional):
  box           [w, h]   share of the hex the round bodies (alpha >= 0.6) are fitted into. Default [0.8, 0.82]
  shift         [x, y]   offset of the content in hex widths (+x right, +y down). Default [0.07, -0.06]
  escape_x_min  float    metal may cross the rim only right of this x (share of width); keeps the crosshair
                         (lower left) inside. Default 0.4. Use 2.0 to forbid any breakout.
  bloom         bool     glow on hot saturated pixels (plumes, crosshair). Default true
  texture / cancel_texture  output texture names. Default T_AimAbility_<Name> / T_Cancel_AimAbility_<Name>;
                cancel_texture null = no cancel version
  hex           "red" (aim abilities, default), "blue" (unit commands) or "green" (economy / engineer actions)
  hex_h         half height of the hex in 180-px units. Default 71.5 (all red/blue PBR icons so far); the old
                T_AB_* / T_AimAbility_* textures measure 79 (rim line at y 11..13), use 79 to line up with them
"""
import json, math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
GAME_SIZE = 180
WORK = 540
DEFAULTS = {"box": [0.8, 0.82], "shift": [0.07, -0.06], "escape_x_min": 0.4, "bloom": True}


# ---------------------------------------------------------------- hex
HEX_H = 71.5


def hex_dist(size, H=None):
    """Signed inward distance (in 180-px units) to the edge of the pointy-left/right action hex."""
    s = size / 180.0
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    x = np.abs((xx + 0.5) / s - 90.0)
    y = np.abs((yy + 0.5) / s - 90.0)
    W, H = 90.0, (HEX_H if H is None else H)
    return np.minimum(H - y, (H * W - (H * x + (W / 2) * y)) / math.sqrt(H * H + W * W / 4))


def band(d, a, b, soft=0.6):
    return np.clip((d - a) / soft + 0.5, 0, 1) * np.clip((b - d) / soft + 0.5, 0, 1)


def _over(rgba, col, alpha):
    a = alpha[..., None]
    src = np.asarray(col, np.float32)
    src = src[None, None, :] if src.ndim == 1 else src
    out_a = a + rgba[..., 3:4] * (1 - a)
    rgba[..., :3] = (src * a + rgba[..., :3] * rgba[..., 3:4] * (1 - a)) / np.maximum(out_a, 1e-6)
    rgba[..., 3:4] = out_a


# Hex colour themes, measured on the old action icons (red = aim abilities, blue = unit commands).
HEX_THEMES = {
    "red": dict(glow=(255, 0, 0), fill_rim=(122, 4, 3), fill_mid=(80, 5, 4), line=(179, 2, 2),
                edge=(253, 169, 171), core=(255, 200, 200)),
    "blue": dict(glow=(0, 132, 255), fill_rim=(3, 65, 124), fill_mid=(4, 40, 77), line=(2, 93, 179),
                 edge=(169, 216, 253), core=(205, 232, 255)),
    # measured on T_AB_Harvest / T_AB_DigIn / T_AB_HarvestMetal (same rim layout as red/blue); core = edge lifted
    # ~40 % toward white like the red/blue cores
    "green": dict(glow=(0, 255, 97), fill_rim=(3, 124, 50), fill_mid=(4, 77, 32), line=(2, 179, 70),
                  edge=(169, 253, 200), core=(205, 255, 222)),
}
HEX = HEX_THEMES["red"]


def make_hex(size, rim_only=False, theme=None, hex_h=None):
    th = HEX_THEMES[theme] if theme else HEX
    d = hex_dist(size, hex_h)
    rgba = np.zeros((size, size, 4), np.float32)
    if not rim_only:
        _over(rgba, th["glow"], np.clip(1 + d / 17.0, 0, 1) ** 2 * 0.2 * (d < 0.5))
        t = np.clip((d - 3.0) / 22.0, 0, 1)[..., None]
        fr, fm = np.asarray(th["fill_rim"], np.float32), np.asarray(th["fill_mid"], np.float32)
        _over(rgba, fr * (1 - t) + fm * t, (0.76 - 0.06 * t[..., 0]) * np.clip(d / 0.6 + 0.5, 0, 1))
    _over(rgba, th["line"], band(d, 6.0, 8.6) * 0.9)
    if not rim_only:
        _over(rgba, th["edge"], band(d, 0.0, 2.6))
        _over(rgba, th["core"], band(d, 0.7, 1.9) * 0.5)
    rgba[..., 3] *= 255.0
    return Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA"), d


# ---------------------------------------------------------------- content
def body_bbox(im, thr=0.6):
    a = np.asarray(im)[:, :, 3] / 255.0
    ys, xs = np.nonzero(a >= thr)
    return xs.min(), ys.min(), xs.max() + 1, ys.max() + 1


def bloom(im, thr=200, radius=0.02, amount=0.9):
    arr = np.asarray(im).astype(np.float32)
    lum = arr[..., :3].max(-1)
    sat = lum - arr[..., :3].min(-1)
    hot = ((lum > thr) & (sat > 90)).astype(np.float32)[..., None] * arr[..., :3] * (arr[..., 3:4] / 255)
    g = Image.fromarray(np.clip(hot, 0, 255).astype(np.uint8), "RGB").filter(ImageFilter.GaussianBlur(im.width * radius))
    g = np.asarray(g).astype(np.float32) * amount
    out = arr.copy()
    out[..., :3] = 255 - (255 - out[..., :3]) * (255 - g) / 255
    out[..., 3] = np.maximum(out[..., 3], np.clip(g.max(-1) * 1.2, 0, 255))
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), "RGBA")


def compose(render_png, cfg, size=WORK):
    global HEX
    cfg = {**DEFAULTS, **cfg}
    HEX = HEX_THEMES[cfg.get("hex", "red")]
    hh = float(cfg.get("hex_h", HEX_H))
    hexim, d = make_hex(size, hex_h=hh)
    src = Image.open(render_png).convert("RGBA")
    if cfg["bloom"]:
        src = bloom(src)
    x0, y0, x1, y1 = body_bbox(src)
    bw, bh = x1 - x0, y1 - y0
    bx, by = cfg["box"]
    sc = min(bx * size / bw, by * size * (2 * hh) / 180 / bh)
    big = src.resize((round(src.width * sc), round(src.height * sc)), Image.LANCZOS)
    cx, cy = (x0 + x1) / 2 * sc, (y0 + y1) / 2 * sc
    ox = round(size / 2 - cx + cfg["shift"][0] * size)
    oy = round(size / 2 - cy + cfg["shift"][1] * size)
    layer = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    layer.alpha_composite(big, (max(ox, 0), max(oy, 0)), (max(-ox, 0), max(-oy, 0)))
    la = np.asarray(layer).astype(np.float32)
    inner = np.clip((d - 9.0) / 1.5, 0, 1)
    escape = (la[..., 3] > 235).astype(np.float32)
    escape *= (np.arange(size)[None, :] > size * cfg["escape_x_min"])
    escape *= (la[..., :3].max(-1) < 225)   # glowing plume / crosshair pixels never escape
    la[..., 3] *= np.maximum(inner, escape)
    out = hexim.copy()
    out.alpha_composite(Image.fromarray(la.astype(np.uint8), "RGBA"))
    # inner red line over the content edge (not over escaping metal) so the picture reads as set into the plate
    rim, _ = make_hex(size, rim_only=True, hex_h=hh)
    r = np.asarray(rim).astype(np.float32)
    r[..., 3] *= band(d, 5.5, 9.0, 1.0) * (1 - escape)
    out.alpha_composite(Image.fromarray(r.astype(np.uint8), "RGBA"))
    return out


# ---------------------------------------------------------------- cancel cross
def cancel(im):
    """Old tool's cross: two red strokes (46,66)-(134,150) and (134,66)-(46,150), 16 px at 180, with a glow."""
    size = im.width
    k = size / 180.0
    lines = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    dr = ImageDraw.Draw(lines)
    c = (255, 35, 55, 255)
    for a, b in (((46, 66), (134, 150)), ((134, 66), (46, 150))):
        dr.line([a[0] * k, a[1] * k, b[0] * k, b[1] * k], fill=c, width=round(16 * k))
    glow = lines.filter(ImageFilter.GaussianBlur(3.0 * k))
    g = np.asarray(glow).astype(np.float32)
    g[..., 3] *= 0.8
    shadow = np.asarray(lines.filter(ImageFilter.GaussianBlur(2.0 * k))).astype(np.float32)
    shadow[..., :3] = 0
    shadow[..., 3] *= 0.55
    out = im.copy()
    out.alpha_composite(Image.fromarray(shadow.astype(np.uint8), "RGBA"), (round(1 * k), round(2 * k)))
    out.alpha_composite(Image.fromarray(g.astype(np.uint8), "RGBA"))
    out.alpha_composite(lines)
    return out


def load_cfg(name):
    """designs/<name>.json, also in sub folders (designs/cmd/...)."""
    for root, _, files in os.walk(os.path.join(HERE, "designs")):
        if f"{name}.json" in files:
            return json.load(open(os.path.join(root, f"{name}.json")))
    return {}


def build(render_dir, out_dir, name):
    os.makedirs(os.path.join(out_dir, "preview"), exist_ok=True)
    cfg = load_cfg(name)
    tex = cfg.pop("texture", f"T_AimAbility_{name}")
    tex_x = cfg.pop("cancel_texture", f"T_Cancel_AimAbility_{name}")
    big = compose(os.path.join(render_dir, f"{name}.png"), cfg)
    big.save(os.path.join(out_dir, "preview", f"{name}_540.png"))
    big.resize((GAME_SIZE, GAME_SIZE), Image.LANCZOS).save(os.path.join(out_dir, f"{tex}.png"))
    if tex_x:   # "cancel_texture": null -> no cancel version
        big_x = cancel(big)
        big_x.save(os.path.join(out_dir, "preview", f"{name}_Cancel_540.png"))
        big_x.resize((GAME_SIZE, GAME_SIZE), Image.LANCZOS).save(os.path.join(out_dir, f"{tex_x}.png"))
    print("ICON", name)


if __name__ == "__main__":
    rd, od = sys.argv[1], sys.argv[2]
    for n in sys.argv[3:]:
        build(rd, od, n)
