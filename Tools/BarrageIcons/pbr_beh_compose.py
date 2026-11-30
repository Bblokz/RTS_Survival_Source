"""Puts a pbr_icon_lib render into a behaviour-icon hex (T_Beh_*) in that icon's own colour.

The behaviour hexes share one rim layout and differ only in hue (measured on the old T_Beh_* at 180 px, top edge):
outer glow (7 px, alpha ~0.1-0.2), light line (d 0-3, opaque), dark band (d 3-7, alpha ~0.75), inner line (d 7-9,
alpha ~0.84), translucent fill (alpha ~0.7). Red, green and gold also glow toward the centre; red adds a ray burst.
The shape is the original near-regular hex (top edge at y 11 of 180), not pbr_icon_compose's squashed one.

Usage: python pbr_beh_compose.py <render_dir> <out_dir> <Variant> [<Variant> ...]
A variant is "<Icon>_<A|B>": reads <render_dir>/<Variant>.png and behaviours/<Variant>.json (or behaviours/<Icon>.json).
Writes <out_dir>/preview/<Variant>_540.png and <out_dir>/<Variant>_180.png.

JSON keys (all optional except hex):
  hex           palette name: red, blue, green, gold, yellowgreen, purple, cyan
  box           [w, h]  share of the hex the object bodies (alpha >= 0.6) are fitted into. Default [0.72, 0.72]
  shift         [x, y]  offset in hex widths (+x right, +y down). Default [0, 0]
  escape_x_min  float   metal may cross the rim only right of this x share (0 = anywhere). Default 2.0 (no breakout)
  bloom         bool    glow on hot saturated pixels. Default true
"""
import json, math, os, sys
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = 540
GAME = 180
DEFAULTS = {"box": [0.72, 0.72], "shift": [0.0, 0.0], "escape_x_min": 2.0, "bloom": True}


def hx(s):
    return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))


# glow, light line, dark band, inner line, fill at the rim, fill colour at the centre, centre glow amount, rays
PALETTES = {
    "red":         dict(glow="ff0000", line="fda9ab", band="780403", inner="b00202", fill="600505", core="d81208", glow_in=0.85, rays=True),
    "blue":        dict(glow="0084ff", line="a9d8fd", band="033e78", inner="025bb0", fill="042a50", core="0a4a8a", glow_in=0.35, rays=False),
    "green":       dict(glow="00ff61", line="a9fdc8", band="037830", inner="02b045", fill="044f21", core="1fa82a", glow_in=0.75, rays=False),
    "gold":        dict(glow="ff9e1e", line="feecc4", band="945611", inner="c07417", fill="75410d", core="d08a30", glow_in=0.75, rays=False),
    "yellowgreen": dict(glow="f9ff00", line="fdfca9", band="747803", inner="abb002", fill="4c4f04", core="6e7408", glow_in=0.35, rays=False),
    "purple":      dict(glow="8400ff", line="cea9fd", band="320084", inner="5200b7", fill="1d015f", core="3a10a0", glow_in=0.45, rays=False),
    "cyan":        dict(glow="00ffff", line="00ffff", band="008693", inner="008693", fill="005c6d", core="007f8e", glow_in=0.3, rays=False, glow_a=0.45, fill_a=0.6),
}


def hex_dist(size, H=79.0, W=90.0):
    """Signed inward distance (180-px units) to the outer edge of the pointy-left/right hex."""
    s = size / 180.0
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    x = np.abs((xx + 0.5) / s - 90.0)
    y = np.abs((yy + 0.5) / s - 90.0)
    return np.minimum(H - y, (H * W - (H * x + (W / 2) * y)) / math.sqrt(H * H + W * W / 4)), (xx + 0.5) / s - 90.0, (yy + 0.5) / s - 90.0


def band(d, a, b, soft=0.6):
    return np.clip((d - a) / soft + 0.5, 0, 1) * np.clip((b - d) / soft + 0.5, 0, 1)


def _over(rgba, col, alpha):
    a = alpha[..., None]
    src = np.asarray(col, np.float32)
    src = src[None, None, :] if src.ndim == 1 else src
    out_a = a + rgba[..., 3:4] * (1 - a)
    rgba[..., :3] = (src * a + rgba[..., :3] * rgba[..., 3:4] * (1 - a)) / np.maximum(out_a, 1e-6)
    rgba[..., 3:4] = out_a


def make_hex(size, pal, rim_only=False):
    p = PALETTES[pal]
    d, x, y = hex_dist(size)
    rgba = np.zeros((size, size, 4), np.float32)
    glow, line, bandc, inner = (np.array(hx(p[k]), np.float32) for k in ("glow", "line", "band", "inner"))
    fill, core = np.array(hx(p["fill"]), np.float32), np.array(hx(p["core"]), np.float32)
    if not rim_only:
        _over(rgba, glow, np.clip(1 + d / 11.0, 0, 1) ** 1.5 * p.get("glow_a", 0.2) * (d < 0.5))
        # fill: rim colour, glowing toward the centre (radial), red with a soft ray burst
        r = np.sqrt(x * x + y * y) / 80.0
        g = np.clip(1.0 - r, 0, 1) ** 1.6 * p["glow_in"]
        if p["rays"]:
            ang = np.arctan2(y, x)
            rays = 0.5 + 0.5 * np.cos(ang * 18.0) * np.cos(ang * 7.0 + 0.6)
            g = g * (0.7 + 0.5 * rays ** 2)
        g = np.clip(g, 0, 1)[..., None]
        fillcol = fill[None, None, :] * (1 - g) + core[None, None, :] * g
        t = np.clip((d - 3.0) / 8.0, 0, 1)[..., None]
        col = bandc[None, None, :] * (1 - t) + fillcol * t
        fa = p.get("fill_a", 0.71)
        alpha = (0.76 * (1 - t[..., 0]) + fa * t[..., 0] + 0.15 * g[..., 0]) * np.clip(d / 0.6 + 0.5, 0, 1)
        _over(rgba, col, np.clip(alpha, 0, 1))
    _over(rgba, inner, band(d, 7.0, 9.0) * 0.84)
    if not rim_only:
        _over(rgba, line, band(d, 0.0, 3.0))
    rgba[..., 3] *= 255.0
    return Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA"), d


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
    cfg = {**DEFAULTS, **cfg}
    pal = cfg["hex"]
    hexim, d = make_hex(size, pal)
    src = Image.open(render_png).convert("RGBA")
    if cfg["bloom"]:
        src = bloom(src)
    x0, y0, x1, y1 = body_bbox(src)
    bw, bh = x1 - x0, y1 - y0
    bx, by = cfg["box"]
    sc = min(bx * size / bw, by * size * 158 / 180 / bh)
    big = src.resize((max(1, round(src.width * sc)), max(1, round(src.height * sc))), Image.LANCZOS)
    cx, cy = (x0 + x1) / 2 * sc, (y0 + y1) / 2 * sc
    ox = round(size / 2 - cx + cfg["shift"][0] * size)
    oy = round(size / 2 - cy + cfg["shift"][1] * size)
    layer = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    layer.alpha_composite(big, (max(ox, 0), max(oy, 0)), (max(-ox, 0), max(-oy, 0)))
    la = np.asarray(layer).astype(np.float32)
    inner = np.clip((d - 9.0) / 1.5, 0, 1)
    escape = (la[..., 3] > 235).astype(np.float32)
    escape *= (np.arange(size)[None, :] > size * cfg["escape_x_min"])
    escape *= (la[..., :3].max(-1) < 225)
    la[..., 3] *= np.maximum(inner, escape)
    out = hexim.copy()
    out.alpha_composite(Image.fromarray(la.astype(np.uint8), "RGBA"))
    rim, _ = make_hex(size, pal, rim_only=True)
    r = np.asarray(rim).astype(np.float32)
    r[..., 3] *= band(d, 6.5, 9.5, 1.0) * (1 - escape)
    out.alpha_composite(Image.fromarray(r.astype(np.uint8), "RGBA"))
    return out


def load_cfg(variant):
    for n in (variant, variant.rsplit("_", 1)[0]):
        p = os.path.join(HERE, "behaviours", f"{n}.json")
        if os.path.exists(p):
            return json.load(open(p))
    raise SystemExit(f"no behaviours/{variant}.json or icon json with a 'hex' palette")


def build(render_dir, out_dir, variant):
    os.makedirs(os.path.join(out_dir, "preview"), exist_ok=True)
    big = compose(os.path.join(render_dir, f"{variant}.png"), load_cfg(variant))
    big.save(os.path.join(out_dir, "preview", f"{variant}_540.png"))
    big.resize((GAME, GAME), Image.LANCZOS).save(os.path.join(out_dir, f"{variant}_180.png"))
    print("ICON", variant)


if __name__ == "__main__":
    rd, od = sys.argv[1], sys.argv[2]
    for v in sys.argv[3:]:
        build(rd, od, v)
