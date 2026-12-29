# Re-bakes the farm tractors' D / N / ORM / Burnt_ORM with worn semi-gloss paint, bare-steel edges, steel tracks and
# real normal relief (system python: numpy + cv2). Run after the Blender pipeline's paint_tractors.py, then import
# with ue_import_pbr.py. The pipeline folder is only read.
#   python bake_pbr.py [out_dir]
import json
import os
import sys

import cv2
import numpy as np

PIPELINE = r"D:\Blender\BlenderProjects\BlenderTanks\FarmTractors"
sys.dont_write_bytecode = True
sys.path.insert(0, PIPELINE)
from paint_tractors import M, MATS, PALETTE, DUST, MUD, RUST, RUST_DARK, PRIMER, OIL, fbm, load, mix, sstep, texel_size

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                          "..", "..", "..", "Saved", "FarmTractors", "pbr")
# sRGB 0-255. Metal texels need >= ~0.3 linear (150+ sRGB) or they render black.
STEEL_BRIGHT = np.array((164, 158, 148), np.float32)
STEEL_MID = np.array((146, 139, 129), np.float32)
TRACK = np.array((122, 112, 100), np.float32)


def paint(name):
    valid, P3, N3, C2, E2, AO2 = load(name)
    H, W = valid.shape
    idx = np.nonzero(valid.ravel())[0]
    P = P3.reshape(-1, 3)[idx].astype(np.float32)
    N = N3.reshape(-1, 3)[idx].astype(np.float32)
    C = C2.ravel()[idx]
    E = E2.ravel()[idx].astype(np.float32)
    AO = AO2.ravel()[idx].astype(np.float32)
    z = P[:, 2]
    pal = PALETTE[name]
    n = len(idx)

    def cls(*names):
        return np.isin(C, [M[k] for k in names])

    painted = cls("paint_body", "paint_wheel", "grille_frame", "cast_iron")
    wheels = C == M["paint_wheel"]
    convex = E * sstep(0.08, 0.45, AO)
    low = np.clip(1 - z / 1.3, 0, 1)
    up = np.clip(N[:, 2], 0, 1)
    vert = 1 - np.abs(N[:, 2])

    nz_macro = fbm(P, 1.3, 3, 1)
    nz_mid = fbm(P, 4.0, 4, 2)
    nz_fine = fbm(P, 14.0, 3, 3)
    nz_streak = fbm(P, 1.0, 4, 4, scale=(16, 16, 1.4))
    nz_gloss = fbm(P, 2.4, 3, 21)

    col = np.zeros((n, 3), np.float32)
    rough = np.full(n, 0.6, np.float32)
    metal = np.zeros(n, np.float32)
    height = np.zeros(n, np.float32)  # metres, for the normal map

    # ---- base colours (paint as before)
    body = np.array(pal["paint"], np.float32)
    col[:] = body
    col[wheels] = np.array(pal["wheel"], np.float32)
    col[C == M["grille_frame"]] = body * 0.92
    col[C == M["cast_iron"]] = body * 0.78
    # worn semi-gloss: large glossy / chalky patches
    paint_r = np.clip(0.43 + (nz_gloss - 0.5) * 0.38 + (nz_mid - 0.5) * 0.16 + (nz_fine - 0.5) * 0.08, 0.3, 0.6)
    rough[painted] = paint_r[painted]
    m = C == M["bare_steel"]
    col[m], rough[m], metal[m] = STEEL_MID, 0.4, 0.9
    m = C == M["track_steel"]
    col[m], rough[m], metal[m] = TRACK, 0.52, 0.8
    m = C == M["radiator_core"]
    col[m], rough[m] = np.array((44, 44, 42), np.float32), 0.75
    m = C == M["exhaust"]
    col[m], rough[m], metal[m] = mix(RUST, RUST_DARK * 0.6, sstep(1.5, 2.4, z[m]))[...], 0.87, 0.1
    scale_m = sstep(0.5, 0.62, nz_mid) * m  # heat-blued steel showing through the exhaust rust
    col = mix(col, np.array((116, 104, 96), np.float32), scale_m * 0.8)
    rough = mix(rough, 0.48, scale_m)
    metal = mix(metal, 0.65, scale_m)
    m = C == M["rubber_hose"]
    col[m], rough[m] = np.array((32, 30, 28), np.float32), 0.85
    m = C == M["seat"]
    if pal["seat"] == "leather":
        col[m], rough[m] = np.array((74, 50, 36), np.float32), 0.55
        crack = fbm(P[m], 30, 3, 9)
        col[m] *= (0.85 + 0.25 * crack)[:, None]
        height[m] += (crack - 0.5) * 0.0015
    else:
        col[m], rough[m], metal[m] = STEEL_MID * 0.95, 0.45, 0.85

    # ---- paint variation and sun fade (faded paint is chalkier)
    col[painted] *= (0.9 + 0.2 * nz_macro[painted])[:, None]
    lum = col.mean(axis=1, keepdims=True)
    fade_a = up ** 1.5 * 0.2 * (0.6 + 0.6 * nz_mid) * painted
    col = mix(col, lum * 1.15 + np.array((4, 4, 2), np.float32), (fade_a * (metal < 0.3))[:, None])
    rough = rough + fade_a * 0.25

    # ---- oil and grime on the engine castings
    m = C == M["cast_iron"]
    oil = sstep(0.45, 0.7, nz_mid + (1 - AO) * 0.5) * m
    col = mix(col, OIL, oil * 0.75)
    rough = mix(rough, 0.26, oil)

    # ---- edge wear: primer ring, bare steel inside, partly rusted
    wear = convex * (0.75 + 0.9 * nz_fine) * np.where(wheels, 1.25, 1.0) * (1.45 if name == "S65" else 1.0)         + sstep(0.68, 0.73, fbm(P, 9.0, 3, 5)) * 0.8 * np.maximum(up, wheels * 0.8)
    chip = sstep(0.52, 0.60, wear) * painted
    bare = sstep(0.68, 0.76, wear) * painted
    col = mix(col, PRIMER * (0.9 + 0.2 * nz_fine[:, None]), chip * 0.85)
    old = sstep(0.5, 0.64, nz_mid)
    col = mix(col, mix(STEEL_BRIGHT * (0.92 + 0.16 * nz_fine[:, None]), RUST, old), bare)
    metal = mix(metal, mix(0.95, 0.1, old), bare)
    rough = mix(rough, mix(0.34 + 0.12 * nz_fine, 0.86, old), bare)
    height -= chip * 0.0007

    # ---- rust: patches low down, streaks on vertical faces, pitting on bare steel parts
    rust_p = sstep(0.66, 0.76, nz_macro * 0.5 + nz_mid * 0.5 + low * 0.3 + (1 - AO) * 0.15) * painted
    rust_p = rust_p * np.where(wheels, 0.6, 1.0)
    col = mix(col, mix(RUST_DARK, RUST, nz_fine * 0.7), rust_p * 0.8)
    rough = mix(rough, 0.81, rust_p)
    metal = mix(metal, 0.08, rust_p)
    streak = sstep(0.6, 0.78, nz_streak) * vert * (0.35 + 0.65 * sstep(0.3, 0.6, nz_macro)) * painted
    col = mix(col, RUST * 0.85, streak * 0.55)
    rough = mix(rough, 0.65, streak * 0.6)
    metal = metal * (1 - streak * 0.8)
    steel_parts = cls("bare_steel", "track_steel")
    rust_s = sstep(0.48, 0.66, nz_mid + low * 0.12 + (1 - convex) * 0.1 - 0.1 * (C == M["track_steel"])) * steel_parts
    col = mix(col, mix(RUST, RUST_DARK, nz_fine), rust_s * 0.9)
    metal = mix(metal, 0.12, rust_s)
    rough = mix(rough, 0.85, rust_s)
    # polished: grousers, lugs and rim edges worn bright
    m = cls("track_steel") | ((C == M["bare_steel"]) & (z < 0.5))
    polish = sstep(0.12, 0.45, convex) * m
    # ground contact also wears the flat track plates in patches
    polish = np.maximum(polish, sstep(0.45, 0.65, nz_gloss) * (C == M["track_steel"]) * 0.75)
    polish = polish * (0.15 + 0.85 * sstep(0.38, 0.6, fbm(P, 7.0, 3, 51)))  # patchy, so rust and soil stay
    col = mix(col, STEEL_BRIGHT, polish * 0.7)
    metal = mix(metal, 0.95, polish)
    rough = mix(rough, 0.28 + 0.25 * nz_mid, polish)

    # ---- radiator honeycomb (core faces fore/aft): a dark, matte mesh. Bright or metal wires read as pale cloth.
    core = (C == M["radiator_core"]) & (np.abs(N[:, 0]) > 0.7)
    cy, cz = P[core, 1] / 0.011, P[core, 2] / 0.0065
    cell = np.minimum(np.abs(np.mod(cy + 0.5 * (np.floor(cz) % 2), 1) - 0.5),
                      np.abs(np.mod(cz, 1) - 0.5) * 1.6)
    wall = cell < 0.12
    height[core] += np.where(wall, 0.0, -0.0015)
    col[core] *= np.where(wall, 1.25, 0.55)[:, None]
    metal[core] = np.where(wall, 0.1, 0.0)
    rough[core] = np.where(wall, 0.65, 0.75)

    # ---- relief: everything here must also hold on the burnt wreck, which shares the normal map
    sheet = cls("paint_body", "paint_wheel", "grille_frame", "seat")
    height += sheet * (fbm(P, 3.2, 3, 31) - 0.5) * 0.016                 # soft panel dents
    height += painted * (fbm(P, 38, 2, 32) - 0.5) * 0.0005               # brush / orange peel
    pit = fbm(P, 45, 3, 33) - 0.5
    height += np.clip(rust_p + rust_s + (C == M["exhaust"]), 0, 1) * pit * 0.004
    height += (C == M["cast_iron"]) * (fbm(P, 60, 2, 11) - 0.5) * 0.0018
    height += cls("track_steel", "bare_steel") * (fbm(P, 28, 3, 34) - 0.5) * 0.0022
    height -= sstep(0.1, 0.7, E) * 0.0035                                # rounded edges catch the light

    # ---- dust on top, mud low, soil packed on wheels and tracks (same colour as before, less flattening)
    dust = sstep(0.5, 0.95, N[:, 2]) * (0.12 + 0.35 * nz_mid) + (1 - AO) * 0.1 * up
    dust = np.clip(dust, 0, 0.45) * (1 - 0.6 * bare * (1 - old))
    col = mix(col, DUST * (0.9 + 0.2 * nz_fine[:, None]), dust)
    rough = mix(rough, 0.66, dust * 0.9)
    metal = metal * (1 - dust * 0.6)
    splash = sstep(0.6, 0.0, z) * sstep(0.5, 0.72, nz_mid + nz_fine * 0.4) * 0.7
    running = cls("track_steel", "paint_wheel") | ((C == M["bare_steel"]) & (z < 0.8))
    running = running | ((C == M["cast_iron"]) & (z < (0.5 if name == "STZ1" else 0.75)))
    packed = running * sstep(0.45, 0.75, (1 - AO) + nz_mid * 0.5 + (C == M["track_steel"]) * 0.25) *         sstep(1.2, 0.2, z)
    packed = packed * (1 - polish * 0.85) * np.where(C == M["track_steel"], 0.6, 1.0)
    mud = np.clip(splash * (1 - polish * 0.7) + packed, 0, 0.95)
    col = mix(col, MUD * (0.85 + 0.3 * nz_fine[:, None]), mud)
    rough = mix(rough, 0.93, mud)
    metal = metal * (1 - mud)
    height += mud * (nz_fine - 0.3) * 0.003

    col *= (0.72 + 0.28 * AO)[:, None]
    # metal needs a light base colour or it renders black: lift metallic texels to ~0.32 linear
    lin = np.maximum(((np.clip(col, 0, 255) / 255.0) ** 2.2).mean(axis=1), 0.01)
    lift = np.clip(0.30 / lin, 1, 4) ** (1 / 2.2)
    col *= (1 + (lift - 1) * sstep(0.3, 0.8, metal))[:, None]
    col = np.clip(col, 0, 255)
    rough = np.clip(rough, 0.2, 0.96)
    metal = np.clip(metal, 0, 1)

    def to_img(vals, ch, fill):
        img = np.empty((H * W, ch), np.float32)
        img[:] = fill
        img[idx] = vals.reshape(n, ch)
        return img.reshape(H, W, ch)

    D = to_img(col, 3, col.mean(axis=0))
    ORM = to_img(np.stack([AO * 255, rough * 255, metal * 255], 1), 3, (255, 150, 0))
    Hm = to_img(height, 1, 0.0)[..., 0]

    ts = texel_size(P3, valid)
    Hb = cv2.GaussianBlur(Hm, (5, 5), 1.0)
    gx = (np.roll(Hb, -1, 1) - np.roll(Hb, 1, 1)) / (2 * ts)
    gy = (np.roll(Hb, -1, 0) - np.roll(Hb, 1, 0)) / (2 * ts)
    vmask = valid & np.roll(valid, 1, 1) & np.roll(valid, -1, 1) & np.roll(valid, 1, 0) & np.roll(valid, -1, 0)
    gx[~vmask] = 0
    gy[~vmask] = 0
    gx, gy = np.clip(gx, -0.6, 0.6), np.clip(gy, -0.6, 0.6)
    nx, ny_gl = -gx, gy
    nl = np.sqrt(nx * nx + ny_gl * ny_gl + 1)
    NDX = np.stack([nx / nl, -ny_gl / nl, 1 / nl], -1)

    def save(img, fname):
        a = np.clip(img + 0.5, 0, 255).astype(np.uint8)
        cv2.imwrite(os.path.join(OUT, fname), a[..., ::-1])

    save(D, f"T_Tractor_{name}_D.png")
    save(ORM, f"T_Tractor_{name}_ORM.png")
    save((NDX * 0.5 + 0.5) * 255, f"T_Tractor_{name}_N.png")

    # ---- burnt wreck ORM (colour map unchanged): matte soot and ash, rust, a little heat-scaled steel
    rusty = sstep(0.55, 0.8, nz_mid * 0.8 + nz_fine * 0.4 + vert * 0.1)
    brough = 0.9 + (nz_gloss - 0.5) * 0.16 + (nz_fine - 0.5) * 0.08
    brough = mix(brough, 0.8 + (nz_fine - 0.5) * 0.1, rusty)
    brough = mix(brough, 0.95, sstep(0.55, 0.95, N[:, 2]) * sstep(0.35, 0.7, nz_mid) * 0.8)
    scaled = sstep(0.55, 0.68, fbm(P, 5.0, 3, 41) + convex * 0.25) * (1 - rusty)
    brough = mix(brough, 0.6, scaled)
    bmetal = np.zeros(n, np.float32)  # metal over soot-dark colour would render black; the sheen is roughness only
    survive = painted * sstep(0.45, 0.05, z) * sstep(0.35, 0.6, nz_mid)
    brough = np.clip(mix(brough, 0.65, survive), 0.5, 0.97)
    save(to_img(np.stack([AO * 255, brough * 255, bmetal * 255], 1), 3, (255, 230, 0)),
         f"T_Tractor_{name}_Burnt_ORM.png")

    p = C == M["paint_body"]
    shiny = metal > 0.5
    lin = ((col[shiny] / 255.0) ** 2.2).mean(axis=1) if shiny.any() else np.zeros(1)
    stats = {"paint_rough": [float(rough[p].mean()), float(rough[p].std())],
             "paint_rough_median": float(np.median(rough[p])), "rough": [float(rough.mean()), float(rough.std())],
             "metal_cover": float(shiny.mean()), "metal_basecol_linear": [float(lin.mean()), float(np.percentile(lin, 10))],
             "painted_bare_cover": float(((bare * (1 - old)) > 0.5)[painted].mean()),
             "normal_mean_slope": float(np.mean(np.hypot(gx, gy)[valid])),
             "burnt_rough": [float(brough.mean()), float(brough.std())], "coverage_metal_by_class": {
                 k: round(float(metal[C == i].mean()), 2) for i, k in enumerate(MATS) if (C == i).any()},
             "rough_by_class": {k: round(float(rough[C == i].mean()), 2) for i, k in enumerate(MATS) if (C == i).any()}}
    print("BAKED", name, json.dumps(stats))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for nm in ("STZ1", "S65"):
        paint(nm)
