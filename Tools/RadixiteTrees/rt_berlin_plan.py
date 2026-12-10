"""Plan a few Radixite trees on Ger_Berlin (system python). The editor step rt_berlin_place.py seats and spawns them.

Owner request 2026-12-10: "Place a few around on the Berlin map". Where: in the Radixite-mutated zones the Giftschimmer
ground-foliage pass already greens (its berlin_plan.json: Radixite sites + the ring round the ground-zero crater), so trees
and foliage read as one sick zone.
  - Sites 1, 2, 3 of that plan (E1 Boxhagener Trichter and two outer fields): one design per site, 3 trees each
    (a large tree, a second tree, a shrub), 4-18 m outside the outermost crystal.
  - Ground-zero ring 65-120 m from the crater centre: 5 trees, both designs mixed.
  - Left out: site 0 (the start-base crater, harvester and building room), sites 5 and 6 (start-base area) and site 4
    (inside the crater bowl).
  - Never on carriageways, rail, river, sinkholes, ruin cores, bridges or landmark pads (terrain masks dilated 5 m);
    10 m between trees. Every slot gets spare candidates; the editor step takes the first whose trace hits bare
    landscape with no blocking actor within 4.5 m.
Writes Saved/RadixiteTrees/berlin/plan.json + plan_preview.png.
"""
import json
import math
import os

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

GIFT = 'D:/UE5Projects/RTS_Survival/Saved/GroundFoliage/giftschimmer/berlin_plan.json'
TER = 'D:/UE5Projects/RTS_Survival/Saved/Berlin/terrain/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/RadixiteTrees/berlin/'
CORNER, Q, N = -59850.0, 100.0, 1198
SITES = {1: 'Giftlaub', 2: 'Schwarzglut', 3: 'Giftlaub'}
G = ['Giftlaub_Flaschenbaum', 'Giftlaub_Haengegift', 'Giftlaub_Zwillingsbeule', 'Giftlaub_Beulenstrauch']
S = ['Schwarzglut_Dornkrone', 'Schwarzglut_Glutspitze', 'Schwarzglut_Buckeldorn', 'Schwarzglut_Glutdornbusch']
SITE_TREES = {'Giftlaub': [G[0], G[1], G[3]], 'Schwarzglut': [S[0], S[1], S[3]]}
SITE_TREES_ALT = {'Giftlaub': [G[2], G[1], G[3]], 'Schwarzglut': [S[2], S[1], S[3]]}
RING_TREES = [G[0], S[0], G[2], S[2], S[1]]
RING = (6500.0, 12000.0)
MIN_GAP = 1000.0
SPARES = 8


def main():
    os.makedirs(OUT, exist_ok=True)
    gift = json.load(open(GIFT))
    m = np.load(TER + 'Ger_Berlin_masks.npz')
    bad = m['carriageway'] | m['rail'] | m['river'] | m['sinkhole'] | m['ruin_core'] | m['bridge'] | m['landmark_pad']
    bad = ndimage.binary_dilation(bad, iterations=5)
    rng = np.random.RandomState(31)
    chosen = []

    def ok(x, y):
        ix, iy = int(round((x - CORNER) / Q)), int(round((y - CORNER) / Q))
        if not (0 <= ix < N and 0 <= iy < N) or bad[iy, ix]:
            return False
        return all(math.hypot(x - c[0], y - c[1]) >= MIN_GAP for c in chosen)

    slots = []
    for si, design in SITES.items():
        site = gift['sites'][si]
        cx, cy = site['c']
        trees = SITE_TREES[design] if si != 3 else SITE_TREES_ALT[design]
        a0 = rng.uniform(0, 2 * math.pi)
        for k, key in enumerate(trees):
            cands = []
            for tries in range(400):
                a = a0 + k * 0.9 + rng.uniform(-0.6, 0.6) + (tries // 40) * 0.7
                d = site['r'] + rng.uniform(400, 1800)
                x, y = cx + math.cos(a) * d, cy + math.sin(a) * d
                if ok(x, y) and all(math.hypot(x - c[0], y - c[1]) > 250 for c in cands):
                    cands.append((round(x, 1), round(y, 1)))
                    if len(cands) >= SPARES:
                        break
            if cands:
                chosen.append(cands[0])
                slots.append(dict(area='Site%02d' % si, key=key, candidates=cands, yaw=round(float(rng.uniform(0, 360)), 1)))
    cx, cy = gift['crater']
    for k, key in enumerate(RING_TREES):
        cands = []
        a0 = 2 * math.pi * k / len(RING_TREES) + rng.uniform(-0.3, 0.3)
        for tries in range(600):
            a = a0 + rng.uniform(-0.35, 0.35)
            d = rng.uniform(*RING)
            x, y = cx + math.cos(a) * d, cy + math.sin(a) * d
            if ok(x, y) and all(math.hypot(x - c[0], y - c[1]) > 250 for c in cands):
                cands.append((round(x, 1), round(y, 1)))
                if len(cands) >= SPARES:
                    break
        if cands:
            chosen.append(cands[0])
            slots.append(dict(area='Crater', key=key, candidates=cands, yaw=round(float(rng.uniform(0, 360)), 1)))
    json.dump(dict(slots=slots, note='first candidate is preferred; the editor step falls back to the next'), open(OUT + 'plan.json', 'w'), indent=1)
    print('slots', len(slots), [(s['area'], s['key'], len(s['candidates'])) for s in slots])
    pv = Image.open(TER + 'preview.png').convert('RGB')
    dr = ImageDraw.Draw(pv)
    for s in slots:
        for i, (x, y) in enumerate(s['candidates']):
            px, py = (x - CORNER) / Q, (y - CORNER) / Q
            r = 5 if i == 0 else 2
            col = (120, 255, 30) if s['key'].startswith('Gift') else (190, 60, 255)
            dr.ellipse([px - r, py - r, px + r, py + r], fill=col if i == 0 else None, outline=col)
    for i, site in enumerate(gift['sites']):
        px, py = (site['c'][0] - CORNER) / Q, (site['c'][1] - CORNER) / Q
        dr.ellipse([px - site['r'] / Q, py - site['r'] / Q, px + site['r'] / Q, py + site['r'] / Q], outline=(255, 140, 0))
        dr.text((px + 6, py), str(i), fill=(255, 140, 0))
    pv.save(OUT + 'plan_preview.png')


if __name__ == '__main__':
    main()
