"""The tone map of the ground: one picture over the whole landscape (0.5 m a pixel) that says how light, how grey, how calm and how wet a place is.
The eight layers say what lies there; this says what the player must read from above: hill tops, drops, yards, wheel lanes.

    python vel_tone.py      ->  <gen>/T_VEL_GroundTone.png      R brightness / 2, G grey, B share of the fine detail that stays, A warm: 0 cold blue-green, 1 warm brown and straw
"""
import json
import math
import os

import numpy as np
from PIL import Image
from scipy import ndimage

import vel_terrain_gen as tg
from vel_forms import HOLLOWS

PIXELS = 2048
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "ground_tuning.json")) as _handle:
    LAYER_LIGHT = json.load(_handle)["layer_light"]
# the six stands of the workshop (workshop/workshop_layout.py) and the door each tank came out of (y)
YARD_STANDS = [((-6120.0, -31150.0), -30960.0), ((-6050.0, -32120.0), -30960.0), ((-6080.0, -33060.0), -33300.0), ((-6120.0, -34750.0), -34430.0), ((-6350.0, -26850.0), -26330.0), ((-6330.0, -24450.0), -26330.0)]

CALM = ((-20000.0, -29600.0, 5500.0, 8500.0), (-26000.0, 33000.0, 6000.0, 9000.0))      # x, y, full within, gone at (cm)
CALM_BY = 0.50


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def fine(field):
    """A field of the 1 m grid at the picture's pixels (centre of pixel to centre of pixel)."""
    at = (np.arange(PIXELS) + 0.5) * field.shape[0] / PIXELS - 0.5
    i, j = np.meshgrid(at, at, indexing="ij")
    return ndimage.map_coordinates(np.asarray(field, np.float32), [i, j], order=1, mode="nearest")


def lanes(d):
    """1 in the two wheel lanes (cm from the middle)."""
    return np.exp(-((np.abs(d) - 145.0) / 48.0) ** 2)


def paint(g):
    n = {k: fine(tg.fbm(s, w, o)) for k, (s, w, o) in {"far": (201, 70.0, 3), "mid": (202, 24.0, 3), "near": (203, 7.0, 2)}.items()}
    lip, high, deep = fine(g.lip), fine(g.high), fine(g.deep)
    light = np.ones((PIXELS, PIXELS), np.float32)
    grey, calm, earth = np.zeros_like(light), np.ones_like(light), np.zeros_like(light)

    # wide calm forms
    light *= np.exp(0.12 * n["far"] + 0.12 * n["mid"])
    # the forms of vel_forms.py: full strength on open ground, weaker beside a drop (its two tones must stay readable), hardly in the yards and not in the beds
    F = g.forms
    strong = (1.0 - deep) * (1.0 - 0.55 * smooth(2000.0, 700.0, lip)) * (1.0 - 0.7 * fine(np.clip(g.works_paint, 0.0, 1.0)))
    form_light, form_warm = fine(F.light), fine(F.warm)
    hd = fine(np.clip(F.hard_d, -900.0, 900.0))                                                 # every second border of the old fields has a real edge, drawn at half a metre
    near_edge = fine(F.hard_w) * smooth(300.0, 150.0, np.abs(hd))
    a0, b0, a1, b1 = [fine(q) for q in F.hard_look]
    over = smooth(-28.0, 28.0, hd)
    bank = fine(F.hard_bank)
    form_light = form_light * (1.0 - near_edge) + near_edge * (a0 * (1.0 - over) + b0 * over)
    form_warm = form_warm * (1.0 - near_edge) + near_edge * (a1 * (1.0 - over) + b1 * over)
    line = near_edge * smooth(62.0, 30.0, np.abs(hd + 14.0 * n["near"]))                        # the crest of the bank is pale, the ditch is dark; beside the bank a dark foot
    form_light = form_light * (1.0 - line) + line * (1.42 * bank + 0.46 * (1.0 - bank))
    form_light *= 1.0 - 0.32 * near_edge * bank * smooth(60.0, 85.0, hd) * smooth(170.0, 110.0, hd)
    light *= np.exp(np.log(np.maximum(form_light, 0.2)) * strong)
    strong = strong * (1.0 - fine(g.yard))                                                      # the yard is one packed floor, no parcels
    base = 0.5 + (form_warm - 0.5) * np.maximum(strong, 0.35)
    calm = fine(F.calm) * (0.85 + 0.15 * smooth(-0.3, 0.4, n["mid"]))
    # hill tops: lighter and greyer; a pale brink, so that the drop has an edge
    light *= 1.0 + 0.24 * high
    soil = high * smooth(0.02, 0.42, fine(tg.fbm(207, 17.0, 3)) + 0.18 * n["near"])          # bare brown places: the hill top is no even pale plate
    light *= 1.0 - 0.10 * soil
    grey = np.maximum(grey, 0.20 * high * (1.0 - 0.85 * soil))
    earth = np.maximum(earth, 0.45 * soil)
    hem = 100.0 + 500.0 * smooth(-0.55, 0.65, fine(tg.fbm(209, 9.0, 2)) + 0.35 * n["mid"])                 # 1 to 6 m wide, never the same for long (critic, round 6)
    light *= 1.0 + 0.16 * high * smooth(hem, 0.35 * hem, lip + 50.0 * n["near"]) * smooth(-0.45, 0.25, n["mid"] + 0.4 * n["near"])
    # below every north rim: a dark band, 15 to 20 m wide
    band, k0 = np.zeros((tg.VX, tg.VY)), (g.high > 0.5).astype(float)
    for k in range(1, 21):
        shifted = np.zeros_like(k0)
        shifted[:-k] = k0[k:]                                    # rows run from north to south: the hill lies k metres to the south
        band = np.maximum(band, shifted * (1.0 - float(smooth(12.0, 20.0, float(k)))))
    band = fine(ndimage.gaussian_filter(band * (1.0 - k0), 1.0)) * (1.0 - deep)
    light *= 1.0 - 0.46 * band * (0.90 + 0.10 * n["mid"])
    # the beds: darker than the valley
    brook = fine(np.asarray(g.brook, np.float32)) * deep
    light *= (1.0 - 0.30 * deep * (0.9 + 0.1 * n["mid"])) * (1.0 - 0.30 * brook)
    calm = np.where(deep > 0.5, 0.50, calm)
    light *= np.exp(deep * (0.22 * n["near"] + 0.20 * n["mid"] + 0.12 * n["far"]))                     # mud, leaves and washed places: no repeat of the texture is seen in the bed
    # yards of the lies and the ground round them: dark, so that a lit lie stands out
    ring = np.minimum.reduce([g.road_d[k] for k in ("ring_track", "ring_track_2", "ring_track_3")])
    works = np.zeros((tg.VX, tg.VY))
    for rid in ("works", "works_2", "works_3"):
        works = np.maximum(works, tg.smoothstep(700.0, -500.0, g.signed(g.region(rid).raw["polygon"]) + 900.0 * tg.fbm(204, 30.0, 3) + 350.0 * tg.fbm(205, 11.0, 2)))
    works = fine(ndimage.gaussian_filter(works, 5.0) * (0.86 + 0.14 * tg.fbm(206, 14.0, 3)))                 # it fades out over 15 m: no dark disc
    light *= 1.0 - 0.52 * works * (0.92 + 0.08 * n["mid"])
    grey = np.maximum(grey, 0.15 * works)
    earth = np.maximum(earth, 0.60 * works)
    light *= 1.0 + 0.30 * works * np.exp(-(fine(ring) / 210.0) ** 2)                     # the ring track still reads
    # roads bring their own contrast: two pale wheel tracks, a dark grassy middle, a dark ditch on both sides (critic, round 4: ditch against track 15 points or more)
    wander = 25.0 * n["mid"]
    road = np.minimum(fine(g.road_d["high_road"]), fine(g.road_d["north_road"])) + wander
    body = smooth(520.0, 400.0, road + 60.0 * n["near"]) * (1.0 - deep)
    layer = sum(np.asarray(g.W[k], np.float32) / 255.0 * v for k, v in LAYER_LIGHT.items())
    layer = fine(layer)
    beside = (1.0 - smooth(900.0, 720.0, road)) * (1.0 - deep)
    around = ndimage.gaussian_filter(layer * light * beside, 22.0) / np.maximum(ndimage.gaussian_filter(beside, 22.0), 0.02)
    track = smooth(98.0, 58.0, np.abs(road - 150.0) + 16.0 * n["near"])
    middle = smooth(62.0, 34.0, road + 14.0 * n["near"])
    ditch = fine(g.ditch) * (0.88 + 0.12 * n["near"])
    look = 1.0 + 0.46 * track * (1.0 + 0.10 * n["near"]) - 0.24 * middle * (1.0 - track)
    zone = np.maximum(body, np.clip(1.6 * ditch, 0.0, 1.0)) * (1.0 - deep)
    wanted = np.clip(around / np.maximum(ndimage.gaussian_filter(layer, 1.2), 1e-3), 0.45, 1.9) * look * (1.0 - 0.42 * ditch)
    light = light * (1.0 - zone) + zone * wanted * (1.0 + 0.06 * n["near"] + 0.06 * n["mid"])
    grey = np.where(zone > 0.5, 0.0, grey)
    earth = np.maximum(earth, 0.35 * smooth(520.0, 400.0, road + 60.0 * n["near"]) * (1.0 - deep)) * (1.0 - 0.7 * np.maximum(ditch, middle * body))      # grass between the tracks and in the ditch
    # before the bridges the road stays the road: the last 18 m take the mean light and warmth that this same road has 20 to 40 m before the end (decision of main, 29 December;
    # the package Bridges sets its mud to the same tone). Lanes and patches run through; only the width grows to the bridge's.
    for i in tg.BRG.CROSSINGS:
        if i[0] == "f":
            continue                                                               # a footbridge ends on a trodden path
        s, v, half = g.frames[i]
        c = tg.BRG.crossing(i)
        for sign, end in ((-1.0, c["deck_from_to_m"][0] * 100.0), (1.0, c["deck_from_to_m"][1] * 100.0)):
            off = fine(sign * (np.asarray(s, np.float64) - end))                   # cm before this end, along the axis
            side = fine(np.abs(v))
            here = (np.abs(off) < 6000.0) & (side < 4000.0)
            lane = here & (road < 380.0) & (body > 0.8)
            ref = lane & (off > 2000.0) & (off < 4000.0)
            if ref.sum() < 50:
                raise RuntimeError("no road before the end of " + i)
            wide = 0.85 * smooth(500.0, 120.0, off) * smooth(c["clear_width_m"] * 50.0 + 60.0, c["clear_width_m"] * 50.0 - 60.0, side + 70.0 * n["near"]) * (off > -400.0) * (1.0 - deep) * smooth(600.0, 480.0, road)
            on = np.maximum(body, wide) * smooth(2000.0, 1500.0, off) * (off > -400.0) * here
            shine, few = layer * light, (on > 0.3).astype(np.float32)
            local = ndimage.gaussian_filter(shine * few, 11.0) / np.maximum(ndimage.gaussian_filter(few, 11.0), 0.02)
            light *= 1.0 + on * (np.clip(shine[ref].mean() / np.maximum(local, 1e-4), 0.5, 1.8) - 1.0)
            earth = earth * (1.0 - on) + float(earth[ref].mean()) * on
            light *= 1.0 - 0.14 * on * np.clip(wide - body, 0.0, 1.0)                 # beside the tracks: verge, not track
            grey, calm = grey * (1.0 - on), calm * (1.0 - on) + 0.36 * on
    calm = np.where(body > 0.5, 0.36, calm)
    # ramps and the worn track from each ramp top to its lie
    track = fine(g.ramp_tracks()) + 22.0 * n["mid"]
    if getattr(g, "camp_d", None) is not None:                                 # the lanes of the two camps: narrower, broken by grass
        track = np.minimum(track, 1.35 * fine(g.camp_d) + 22.0 * n["mid"] + 150.0 * np.clip(n["near"] - 0.15, 0.0, 1.0))
    trodden = smooth(330.0, 200.0, track + 50.0 * n["near"]) * (1.0 - 0.9 * body) * (1.0 - deep)
    light *= 1.0 + 0.20 * trodden - 0.34 * trodden * lanes(track)
    earth = np.maximum(earth, 0.7 * trodden)
    ramp = np.zeros((tg.VX, tg.VY))
    for i in tg.BRG.RAMPS:
        s, v, half = g.frames[i]
        ramp = np.maximum(ramp, tg.smoothstep(760.0, 640.0, np.abs(v)) * tg.smoothstep(half + 900.0, half + 200.0, np.abs(s)))
    ramp = fine(ramp)
    calm = np.where(np.maximum(ramp, trodden) > 0.5, 0.36, calm)
    earth = np.maximum(earth, 0.75 * ramp)
    light *= 1.0 - 0.16 * ramp
    earth = np.maximum(earth, 0.55 * smooth(260.0, 90.0, fine(g.ways) + 60.0 * n["near"]) * (1.0 - deep))
    # the workshop's yard: brown earth and coal dust, darker towards the doors, oil where the tanks stand
    yard = fine(g.yard)
    earth = np.maximum(earth, 0.95 * yard)
    grey = grey * (1.0 - yard)
    calm = np.where(yard > 0.4, 0.62, calm)
    coal = fine(g.coal)
    light *= (1.0 - 0.14 * yard) * (1.0 - 0.34 * coal) * (1.0 + 0.16 * yard * n["mid"])
    earth *= 1.0 - 0.45 * coal
    x = (tg.SIZE_X / 2.0) - (np.arange(PIXELS)[:, None] + 0.5) * tg.VX * 100.0 / PIXELS + 50.0
    y = (np.arange(PIXELS)[None, :] + 0.5) * tg.VY * 100.0 / PIXELS - tg.SIZE_Y / 2.0 - 50.0
    rng = np.random.default_rng(208)
    light *= 1.0 - 0.24 * yard * smooth(-6900.0, -5500.0, x + 130.0 * n["mid"])                 # darker towards the hall doors: soot and oil. Tracks are Workshop's own meshes, none are painted
    for (sx, sy), door in YARD_STANDS:
        for _ in range(6):
            ox, oy, r = sx + rng.normal(0, 260.0), sy + rng.normal(0, 190.0), rng.uniform(45.0, 130.0)
            spot = smooth(1.15, 0.55, np.hypot((x - ox) * rng.uniform(0.8, 1.25), y - oy) / r + 0.35 * n["near"])
            light *= 1.0 - 0.55 * spot * yard
    # the two places where every player looks first and longest, the start and the bomb graveyard: calmer, so that units stand out (fine speckle 42 %, wanted under 30)
    for cx, cy, r0, r1 in CALM:
        calm *= 1.0 - CALM_BY * smooth(r1, r0, np.hypot(x - cx, y - cy) + 900.0 * n["mid"])
    # the six broken places: dark churned earth round the hole, pale clay thrown over the paving on one side
    c58, s58 = math.cos(math.radians(58.0)), math.sin(math.radians(58.0))
    broken = fine(g.broken)
    light = light * (1.0 - broken) + broken * (0.72 + 0.16 * n["near"])
    earth, grey = np.maximum(earth, 0.6 * broken), grey * (1.0 - broken)
    for cx, cy in tg.BREAKS:
        d, a = g.break_q(x, y, (cx, cy)) + 0.16 * n["near"], np.arctan2(y - cy, x - cx)
        fan = smooth(0.95, 1.12, d) * smooth(2.1, 1.25, d + 0.35 * np.sin(5.0 * a + cx) * smooth(1.0, 1.6, d))
        light = np.maximum(light, light * (1.0 - fan) + fan * (1.45 + 0.25 * n["near"]))
        light = light * (1.0 - 0.35 * smooth(1.0, 0.7, d))
    heap = smooth(6.0, 60.0, fine(g.scrap_earth) + 14.0 * n["near"])                         # the earth over the scrap: brown, a little rust in it
    light, earth, grey = light * (1.0 - heap) + heap * (0.78 + 0.14 * n["near"]), np.maximum(earth, 0.9 * heap), grey * (1.0 - heap)
    burnt = fine(g.burnt)                                                                      # scorched earth under and 1 to 2 m round the crust plates of the Radixite
    light, earth, grey = light * (1.0 - burnt) + burnt * (0.50 + 0.07 * n["near"]), np.maximum(earth, 0.75 * burnt), grey * (1.0 - burnt)
    # the graveyard: clay thrown up on the side towards the moon, dark earth inside the bowls
    for cx, cy, rad in [(*r.raw["blob"]["at"], 0.75 * r.raw["blob"]["r"]) for r in g.spec.regions if r.id.startswith("crater") and r.raw["blob"]["at"][0] < -20500.0 and r.raw["blob"]["at"][1] > 30000.0] + tg.GRAVE:
        dx, dy = x - cx, y - cy
        d = np.hypot(dx, dy)
        if d.min() > 5000.0:
            continue
        q, to_moon = d / rad + 0.07 * n["near"] + 0.05 * n["mid"], -(dx * c58 + dy * s58) / np.maximum(d, 1.0)
        bowl = smooth(1.0, 0.72, q)
        light = light * (1.0 - 0.45 * bowl)
        rim = smooth(0.94, 1.08, q) * smooth(1.36 + 0.42 * (0.5 + 0.5 * math.sin(cx * 0.021 + cy * 0.013)), 1.16, q + 0.16 * np.sin(6.0 * np.arctan2(dy, dx) + cx)) * smooth(-0.35, 0.55, to_moon + 0.25 * n["near"])
        light = np.maximum(light, light * (1.0 - rim) + rim * (1.55 + 0.35 * math.sin(cx * 0.017 + cy * 0.031) + 0.25 * n["near"]))
        earth = np.maximum(earth, 0.55 * rim)
        grey = grey * (1.0 - rim) + 0.25 * rim
    # standing water: the pools of the wet hollows, and rain in the deepest craters of the graveyard. Nothing else is that dark, so the material knows it by the darkness alone
    pool = fine(F.water)
    for cx, cy, rad in g.pools:
        pool = np.maximum(pool, smooth(0.46, 0.20, np.hypot(x - cx, (y - cy) * 1.25) / rad + 0.17 * n["near"] + 0.05 * n["mid"]))
    # the shore is a smooth distance (m, water below 0), not a mask: the material cuts it at 0.23 between the pixels, so no half-metre steps show from close by (round 8)
    metre, inside = tg.VX / PIXELS, pool > 0.5
    sd = np.where(inside, 0.5 - ndimage.distance_transform_edt(inside), ndimage.distance_transform_edt(~inside) - 0.5) * metre
    sd = ndimage.gaussian_filter(sd.astype(np.float32), 1.8) + 0.30 * n["near"] + 0.22 * fine(tg.fbm(210, 3.2, 2))
    names, count = ndimage.label(inside)                                                        # smoothing eats small pools: every pool keeps the area it had
    whose = names[tuple(ndimage.distance_transform_edt(~inside, return_distances=False, return_indices=True))]
    for k in range(1, count + 1):
        mine, size = whose == k, int((names == k).sum())
        reach = mine & (sd < 4.0)
        sd[mine] -= np.partition(sd[reach], size)[size] if reach.sum() > size else 0.0
    light = np.minimum(np.maximum(light, 0.42), np.where(sd < 3.0, np.interp(sd, [0.0, 0.35, 0.9, 1.5, 3.0], [0.23, 0.30, 0.46, 0.70, 2.0]), 2.0))      # a band of wet mud, then the ground as it was
    shallow = np.interp(sd, [-2.4, -0.35, 0.0], [0.05, 0.16, 0.23])                             # the mud shows through; pools in craters are black nearly up to the shore
    steep = np.interp(sd, [-0.8, 0.0], [0.05, 0.23])
    light = np.where(sd < 0.0, np.where(ndimage.maximum_filter(fine(F.water), 5) > 0.3, shallow, steep), light)
    pool = smooth(0.25, -0.25, sd)
    # what the water mirrors, in the channel "grey" (free there): one narrow streak along the way of the moonlight (yaw 58), broken by ripples, and a soft sheen on the side towards the moon
    c, s = math.cos(math.radians(58.0)), math.sin(math.radians(58.0))
    sheen = np.zeros_like(light)
    for cx, cy, rad in [(h[0], h[1], h[2]) for h in HOLLOWS] + list(g.pools):
        near = np.hypot(x - cx, y - cy) < 1.3 * rad
        w = pool * near
        if w.sum() < 4.0:
            continue
        mx, my = float((w * (x + 0.0 * y)).sum() / w.sum()), float((w * (y + 0.0 * x)).sum() / w.sum())          # the middle of the water itself
        reach = math.sqrt(float(w.sum()) * (tg.VX * 100.0 / PIXELS) ** 2 / math.pi)
        along, across = (x - mx) * c + (y - my) * s, -(x - mx) * s + (y - my) * c
        ripple = np.clip(0.75 + 0.45 * n["near"] + 0.35 * n["mid"], 0.0, 1.0)
        streak = np.exp(-((across + 0.16 * reach * n["near"]) / (0.46 * reach)) ** 2) * smooth(0.85, 0.30, np.abs(along + 0.45 * reach) / reach) * ripple
        side = 0.12 * smooth(0.7, -0.9, along / reach)
        sheen = np.maximum(sheen, near * np.maximum(streak, side))
    grey = grey * (1.0 - pool) + sheen * pool
    return np.dstack([np.clip(light / 2.0, 0.02, 1.0), np.clip(grey, 0, 1), np.clip(calm, 0, 1), np.clip(base + (1.0 - base) * 0.9 * np.clip(earth, 0.0, 1.0), 0, 1)])


def write(g):
    rgba = paint(g)
    Image.fromarray((rgba * 255.0 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(tg.OUT, "T_VEL_GroundTone.png"))
    print("tone map written, light %.2f .. %.2f" % (2 * rgba[..., 0].min(), 2 * rgba[..., 0].max()))


if __name__ == "__main__":
    gen = tg.Gen()
    gen.build_heights()
    gen.build_layers()
    write(gen)
