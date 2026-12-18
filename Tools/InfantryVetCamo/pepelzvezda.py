"""PepelZvezda, the Soviet infantry veterancy camo the owner picked on 2026-12-16 ("Go with star helmet with pepel
matel"): an ash mantle over the shoulders, upper back and pack top, a char body below, worn amber flames up the lower
legs, and a char helmet or hood with a gold-rimmed red star filling the crown (the RTS camera reads the helmet first).

Two painters, chosen by the suit spec's design.mode:

  atlas   the Mosin soldier atlas (SK_RussianSoldier): texels sorted into regions by UV rectangle (skin kept, boots
          darkened, cloth/gear/helmet repainted), the stock fabric folds multiplied in, then wear and grime over all,
          and the keep rectangle restored afterwards. Exactly the Mosin pick (infpaint I7).
  fabric  any other suit: a colour/position rule picks the fabric texels; everything else (masks, gloves, armour,
          straps) stays stock. Mantle edge, hood radius and star size scale with the body height. The hazmat pick.

All spec expressions are numpy expressions over per-texel arrays: r g b (stock colour 0..1), lum, sat, u v (UV 0..1,
v down), x y z (position in m, front +Y, feet at z 0).
"""
import os

import numpy as np
from PIL import Image

import camolib as lib
from camolib import C, mix, noise3, smoothstep

tw = lib.twcamo
NPX = tw.N


def texel_vars(c):
    col = c.atlas[c.ys, c.xs, :3]
    r, g, b = col[:, 0], col[:, 1], col[:, 2]
    mx, mn = col.max(1), col.min(1)
    return {"r": r, "g": g, "b": b, "lum": col.mean(1), "sat": (mx - mn) / np.maximum(mx, 1e-3),
            "u": c.xs / NPX, "v": c.ys / NPX, "x": c.pos[:, 0], "y": c.pos[:, 1], "z": c.pos[:, 2], "np": np}


def expr(c, text, env=None):
    env = env or texel_vars(c)
    return np.asarray(eval(text, {"__builtins__": {}}, env), bool)  # noqa: S307 (tool specs, not user input)


def star(c, layer, key, centre, size, normal=(0, 0, 1), up=(0, 1, 0)):
    return lib.mark(key, c, layer, lib.star_image(rim_frac=0.1), centre, normal, up, size, name="crown_star",
                    max_offset=0.09, min_facing=0.25)


def leak_report(c, key):
    for name, (mask, intended) in lib.MARKS.get((key, c.weapon), {}).items():
        c.leak_report({"%s %s %s" % (c.weapon, key, name): (mask, intended)})


# --- atlas mode (Mosin) --------------------------------------------------------------------------------------------------
def paint_atlas(c, d, key):
    Pk = (c.pos * 100.0).astype(np.float32)
    env = texel_vars(c)
    R = {name: expr(c, text, env) for name, text in d["regions"].items()}
    helmet = R["helmet"]
    seed = d.get("seed", 1)
    e = d.get("mantle_edge_cm", 128.0) + (noise3(Pk, 20, 960 + seed, 2) - 0.5) * 2 * d.get("mantle_amp_cm", 11.0)
    m = smoothstep(e - 2, e + 2, Pk[:, 2])
    fl, co = lib.flames_low(Pk, seed)
    layer = np.tile(C["char"], (c.count, 1)).astype(np.float32)
    layer = mix(layer, C["ash"], m)
    layer = mix(layer, C["amber"] * 0.92, fl)
    layer = mix(layer, C["ember"] * 0.95, co * 0.7)
    layer[helmet] = C["char"] * 1.05
    P = c.pos[helmet]
    crown = np.array([np.median(P[:, 0]), np.median(P[:, 1]), P[:, 2].max()])
    star(c, layer, key, crown, d.get("star_m", 0.26))
    orig = c.atlas[c.ys, c.xs, :3]
    lum = orig.mean(1)
    f0, f1, lo, hi = d.get("fold", [0.45, 0.55, 0.5, 1.35])
    for name in d.get("fold_regions", ["cloth", "gear", "helmet"]):
        msk = R[name]
        if msk.sum():
            rel = lum[msk] / max(np.median(lum[msk]), 1e-3)
            layer[msk] = layer[msk] * np.clip(f0 + f1 * rel, lo, hi)[:, None]
    for name in d.get("darken_regions", ["boots"]):
        layer[R[name]] = orig[R[name]] * d.get("darken", 0.85)
    for name in d.get("keep_regions", ["skin"]):
        layer[R[name]] = orig[R[name]]
    # squad markings (an assault chevron, an armband) stay stock on top of the camo
    keep = expr(c, d["keep"], env) if d.get("keep") else np.zeros(c.count, bool)
    layer[keep] = orig[keep]
    png = c.finish(layer, key, wear=d.get("wear", 0.14), grime=d.get("grime", 0.3))
    out = np.asarray(Image.open(png)).copy()
    atlas = (c.atlas * 255 + 0.5).astype(np.uint8)
    out[c.ys[keep], c.xs[keep]] = atlas[c.ys[keep], c.xs[keep]]
    for u0, v0, u1, v1 in d.get("restore_rects", []):
        out[int(v0 * NPX):int(v1 * NPX), int(u0 * NPX):int(u1 * NPX)] = \
            atlas[int(v0 * NPX):int(v1 * NPX), int(u0 * NPX):int(u1 * NPX)]
    Image.fromarray(out, "RGBA").save(png)
    leak_report(c, key)
    return png


# --- fabric mode (hazmat and the rest) ------------------------------------------------------------------------------------
def body_axis_mask(c, d):
    """Texels near the body's vertical axis (leaves out arms in T-pose and gear on the back)."""
    P = c.pos
    ax = d.get("axis_half_width_m", 0.2)
    return (np.abs(P[:, 0]) < ax) & (P[:, 1] > d.get("axis_min_y_m", -0.15))


def crown_point(c, d, fabric, top):
    P = c.pos
    how = d.get("crown", "head")
    if how == "head":
        m = (P[:, 2] > top - 0.10) & body_axis_mask(c, d)
        centre = np.median(P[m], 0)
        return np.array([centre[0], centre[1], P[m, 2].max()])
    if how == "fabric_top":
        z = P[:, 2]
        sel = fabric & (z > z[fabric].max() - d.get("crown_band_m", 0.04))
        return np.median(P[sel], 0)
    if how == "region":
        helmet = expr(c, d["helmet"])
        Q = P[helmet]
        return np.array([np.median(Q[:, 0]), np.median(Q[:, 1]), Q[:, 2].max()])
    if how == "point":
        return np.asarray(d["crown_point_m"], np.float64)
    raise ValueError("crown: " + how)


def paint_fabric(c, d, key):
    P = c.pos
    Pk = (P * 100.0).astype(np.float32)
    env = texel_vars(c)
    fabric = expr(c, d["fabric"], env)
    seed = d.get("seed", 11)
    top = np.percentile(P[body_axis_mask(c, d), 2], 99.5)
    k = top / 1.85  # body height relative to the Mosin soldier
    crown = crown_point(c, d, fabric, top)
    edge = d.get("edge_frac", 128.0 / 185.0) * 185.0 * k + (noise3(Pk, 20, 961 + seed, 2) - 0.5) * 22
    mantle = smoothstep(edge - 2, edge + 2, Pk[:, 2])
    fl, co = lib.flames_low(Pk / k, seed)
    layer = np.tile(C["char"], (c.count, 1)).astype(np.float32)
    layer = mix(layer, C["ash"], mantle)
    layer = mix(layer, C["amber"] * 0.92, fl)
    layer = mix(layer, C["ember"] * 0.95, co * 0.7)
    if d.get("helmet"):
        hood = expr(c, d["helmet"], env)
    else:
        hr = d.get("head_radius_m", 0.15)
        dist = np.linalg.norm((P - crown)[:, :2], axis=1)
        hood = (P[:, 2] > crown[2] - hr) & (dist < hr * 1.2) & fabric
    layer[hood] = C["char"] * 1.05
    paint_mask = fabric | hood
    orig = c.atlas[c.ys, c.xs, :3]
    lum = orig.mean(1)
    f0, f1, lo, hi = d.get("fold", [0.72, 0.28, 0.72, 1.2])
    rel = lum[paint_mask] / max(np.median(lum[paint_mask]), 1e-3)
    layer[paint_mask] = layer[paint_mask] * np.clip(f0 + f1 * rel, lo, hi)[:, None]
    layer[~paint_mask] = orig[~paint_mask]
    if d.get("crown_override") == "fabric_top":
        z = P[:, 2]
        sel = fabric & (z > z[fabric].max() - 0.04)
        crown = np.median(P[sel], 0)
    changed = star(c, layer, key, crown, d.get("star_m", 0.24))
    keep = ~paint_mask & ~(np.asarray(changed) > 0)
    png = c.finish(layer, key, wear=d.get("wear", 0.12), grime=d.get("grime", 0.25))
    out = np.asarray(Image.open(png)).astype(np.float32) / 255
    out[c.ys[keep], c.xs[keep], :3] = orig[keep]
    Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(png)
    leak_report(c, key)
    return png


def paint_part(part, design, key):
    c = tw.Canvas(part)
    mode = design.get("mode", "fabric")
    png = paint_atlas(c, design, key) if mode == "atlas" else paint_fabric(c, design, key)
    return c, png


def paint_suit(suit, parts, design, key="PZ"):
    """Paint every part (mesh) of a suit on the same texture; the first part's paint wins where it samples, later
    parts fill the texels only they use. Returns the composited PNG path (WORK/<suit>/<suit>_PepelZvezda.png)."""
    out = None
    used = None
    for i, part in enumerate(parts):
        per_part = dict(design, **design.get("per_part", {}).get(part, {}))
        c, png = paint_part(part, per_part, key)
        img = np.asarray(Image.open(png)).copy()
        if out is None:
            out, used = img, c.used.copy()
        else:
            only = c.used & ~used
            out[only] = img[only]
            used |= c.used
            print("%s: %d texels only %s samples" % (suit, int(only.sum()), part))
    folder = os.path.join(lib.WORK, suit)
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, suit + "_PepelZvezda.png")
    Image.fromarray(out, "RGBA").save(path)
    return path


# --- tiles mode (palette textures: every plate samples one flat colour tile) -----------------------------------------------
def paint_tiles(suit, texture_png, design):
    """Recolour whole UV tiles (u0, v0, u1, v1; v down) to Pepel colours, keeping each tile's own light and dark.
    Used where nearly every texel is shared by many surfaces, so a pattern by position cannot work."""
    img = np.asarray(Image.open(texture_png).convert("RGBA")).astype(np.float32) / 255.0
    h, w = img.shape[:2]
    out = img.copy()
    for tile in design["tiles"]:
        u0, v0, u1, v1 = tile["rect"]
        ys, ye, xs, xe = int(v0 * h), int(v1 * h), int(u0 * w), int(u1 * w)
        block = img[ys:ye, xs:xe, :3]
        lum = block.mean(-1)
        rel = lum / max(float(np.median(lum)), 1e-3)
        colour = C[tile["colour"]] * tile.get("factor", 1.0)
        f0, f1, lo, hi = tile.get("fold", [0.6, 0.4, 0.6, 1.3])
        out[ys:ye, xs:xe, :3] = colour[None, None, :] * np.clip(f0 + f1 * rel, lo, hi)[..., None]
    folder = os.path.join(lib.WORK, suit)
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, suit + "_PepelZvezda.png")
    Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(path)
    return path
