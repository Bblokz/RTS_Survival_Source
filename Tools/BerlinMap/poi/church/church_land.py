"""Landscape edits for the church POI: the Gruftweg trench (crypt -> tower cellar) and the ground paint.

The tunnel is a real passage: the landscape is cut 230 cm deep along two axis-aligned legs (2 m flat floor between
66 deg sides, so the Light agent (r 120, eroded 133 cm per side) never fits), with open ramps at the crypt and inside
the tower, and roofed by flagstone slabs whose top is the walkable graveyard / nave floor. Headroom is about 208 cm
under the roof slabs and 180-190 cm under the wall hulls: the Character agent (r 35, h 144) fits.

Heights and paint are computed from the ORIGINAL region (kept once in Saved/BerlinPOI/church/land/orig_*), so every
apply() gives the same result. Vertices: x = -59850 + 100 i, y = -59850 + 100 j (landscape scale 100, z 100).
"""
import math
import os
import struct

import unreal

import church_lib as L

LAND = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/church/land/"
FLOOR = -230.0                       # trench floor below the original ground (cm); 230 keeps >= 180 cm headroom
#                                     under wall hulls / nav boxes (bottom -40) and 208 cm under the roof slabs
# legs: (x0, y0, x1, y1) of the floor centre line (vertex aligned: coordinates = 50 mod 100)
S1 = (-21450.0, -24350.0, -18450.0, -24350.0)      # crypt foot -> junction under the nave (along X)
S2 = (-18450.0, -24350.0, -18450.0, -28350.0)      # junction -> foot of the tower stair (along Y)
CRYPT_RAMP = (-22050.0, -21450.0)                  # x from ground (0) down to FLOOR, at y = -24350
TOWER_RAMP = (-28350.0, -28850.0)                  # y from FLOOR (-28350) up to ground (-28850), at x = -18450
HALF_FLOOR = 100.0                                 # floor vertices at centre +-100 cm (2 m flat floor)
# region exported / imported (vertex indices), generous round the block
REGION_WORLD = (-23600.0, -16200.0, -30800.0, -20600.0)   # x0, x1, y0, y1


def _region():
    land = L.landscape()
    tf = land.get_actor_transform()
    inv = tf.inverse()
    x0, x1, y0, y1 = REGION_WORLD
    lo = inv.transform_location(unreal.Vector(x0, y0, 0))
    hi = inv.transform_location(unreal.Vector(x1, y1, 0))
    i0, i1 = int(math.floor(lo.x)), int(math.ceil(hi.x))
    j0, j1 = int(math.floor(lo.y)), int(math.ceil(hi.y))
    return land, tf, i0, j0, i1, j1


def _layers(land):
    tl = land.get_editor_property("target_layers")
    names = [str(k) for k in tl.keys()]
    infos = [tl[k].get_editor_property("layer_info_obj") for k in tl.keys()]
    return names, infos


def trench_depth(x, y):
    """Depth (cm, <= 0) of the cut at a landscape vertex, 0 outside the trench."""
    d = 0.0
    # S1 (along x at y = S1[1]), including the crypt ramp
    if abs(y - S1[1]) <= HALF_FLOOR + 1:
        r0, r1 = CRYPT_RAMP
        if r0 - 1 <= x <= r1:
            d = min(d, FLOOR * (x - r0) / (r1 - r0))
        elif r1 < x <= S1[2] + HALF_FLOOR + 1:
            d = min(d, FLOOR)
    # S2 (along y at x = S2[0]), including the tower ramp
    if abs(x - S2[0]) <= HALF_FLOOR + 1:
        r0, r1 = TOWER_RAMP          # r0 = floor end (y -28350), r1 = top (y -28850)
        if S2[3] - 1 <= y <= S2[1] + HALF_FLOOR + 1:
            d = min(d, FLOOR)
        elif r1 - 1 <= y < S2[3]:
            d = min(d, FLOOR * (y - r1) / (r0 - r1))
    return d


def apply(paint=True):
    """Cut the trench (and paint) on the loaded map. Keeps the original region once. Returns changed vertex count."""
    os.makedirs(LAND, exist_ok=True)
    land, tf, i0, j0, i1, j1 = _region()
    names, infos = _layers(land)
    orig_h = LAND + "orig_height.r16"
    orig_l = [LAND + "orig_%s.r8" % n for n in names]
    if not os.path.exists(orig_h):
        ok = unreal.RTSShortsLandscapeLibrary.export_landscape_region(land, i0, j0, i1, j1, orig_h, infos, orig_l)
        assert ok, "export failed"
        with open(LAND + "region.txt", "w") as f:
            f.write("%d %d %d %d %s\n" % (i0, j0, i1, j1, " ".join(names)))
    nx, ny = i1 - i0 + 1, j1 - j0 + 1
    h = list(struct.unpack("<%dH" % (nx * ny), open(orig_h, "rb").read()))
    lay = [bytearray(open(p, "rb").read()) for p in orig_l]
    sz = tf.scale3d.z
    changed = 0
    for j in range(ny):
        for i in range(nx):
            wp = tf.transform_location(unreal.Vector(i0 + i, j0 + j, 0))
            d = trench_depth(wp.x, wp.y)
            if d < 0:
                k = j * nx + i
                h[k] = max(0, int(round(h[k] + d * 128.0 / sz)))
                changed += 1
    if paint:
        _paint(tf, i0, j0, nx, ny, names, lay)
    new_h = LAND + "new_height.r16"
    new_l = [LAND + "new_%s.r8" % n for n in names]
    open(new_h, "wb").write(struct.pack("<%dH" % (nx * ny), *h))
    for p, b in zip(new_l, lay):
        open(p, "wb").write(bytes(b))
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(land, i0, j0, i1, j1, new_h,
                                                                  infos if paint else [], new_l if paint else [])
    assert ok, "import failed"
    print("land: trench vertices %d, region %s, paint %s" % (changed, (i0, j0, i1, j1), paint))
    return changed


def restore():
    """Put the original heights and paint back (undo)."""
    land, tf, i0, j0, i1, j1 = _region()
    names, infos = _layers(land)
    ok = unreal.RTSShortsLandscapeLibrary.import_landscape_region(
        land, i0, j0, i1, j1, LAND + "orig_height.r16", infos, [LAND + "orig_%s.r8" % n for n in names])
    print("land restore", ok)


# ------------------------------------------------------------------ paint
PAINT = []     # filled by church_place (zones: (kind, polygon or rect, {layer: weight}))


def _paint(tf, i0, j0, nx, ny, names, lay):
    if not PAINT:
        return
    idx = {n: k for k, n in enumerate(names)}
    for j in range(ny):
        for i in range(nx):
            wp = tf.transform_location(unreal.Vector(i0 + i, j0 + j, 0))
            for poly, mix, strength in PAINT:
                if not L.in_poly(wp.x, wp.y, poly):
                    continue
                k = j * nx + i
                # deterministic breakup so the paint is not a flat fill
                n = 0.5 + 0.5 * math.sin(wp.x * 0.0031 + math.cos(wp.y * 0.0023) * 2.1) * math.cos(wp.y * 0.0027)
                s = strength * (0.55 + 0.45 * n)
                target = {n_: w for n_, w in mix.items()}
                for name, li in idx.items():
                    cur = lay[li][k] / 255.0
                    want = target.get(name, 0.0)
                    lay[li][k] = max(0, min(255, int(round((cur + (want - cur) * s) * 255))))
                tot = sum(lay[li][k] for li in idx.values())
                if tot > 0:
                    for li in idx.values():
                        lay[li][k] = int(round(lay[li][k] * 255.0 / tot))
