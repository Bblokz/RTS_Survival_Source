"""Ger_IntroMission: a few cinder-ash drifts (owner 2026-12-22: "cinder ashfall and make sure to use it somewhat
sparingly"). python ashpaint_gen.py <IN folder>   -> strokes.json, ash_plan.png

IN holds now_*.r8 (paint before today's bare-sand pass: only cells that were pure Sand then may change, so the owner's
own paint stays), fresh_*.r8 (paint now) and actors.json. Every drift has a source (crater, dead tree, wreck) and trails
off along the wind (world Y, across the ripple crests). Applied by emptypaint_apply.py with layer CinderAsh.
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emptypaint_gen as g  # noqa: E402

MAX_DRIFTS = 13
MIN_APART = 62.0            # metres between drifts
SEED = 77


def pick_sources(actors, ok):
    rng = np.random.default_rng(SEED)
    found = []
    for a in actors:
        name = (a[0] + a[1]).lower()
        rank = 0 if 'crater' in name else 1 if 'wreck' in name else 2 if 'deadtree' in name or 'deadwillow' in name else None
        i, j = g.cell(a[2], a[3])
        if rank is None or not (20 < i < g.SX - 20 and 20 < j < g.SY - 20):
            continue
        r, c = int(j), int(i)
        if ok[r - 10:r + 10, c - 10:c + 10].mean() > 0.6:       # room on open ground
            found.append((rank + rng.random() * 1.5, i, j, a[1]))
    picked = []
    for _, i, j, label in sorted(found):
        if all(np.hypot(i - p[0], j - p[1]) > MIN_APART for p in picked):
            picked.append((i, j, label))
        if len(picked) == MAX_DRIFTS:
            break
    return picked


def drifts(sources):
    rng = np.random.default_rng(SEED + 1)
    yy, xx = np.mgrid[0:g.SY, 0:g.SX].astype(float)
    wobble = (g.fbm((g.SY, g.SX), [16, 7], 501) - 0.5) * 16.0
    field = np.full((g.SY, g.SX), -1.0)
    for i, j, _ in sources:
        length, width = rng.uniform(16, 25), rng.uniform(5.0, 7.5)
        t = (yy - (j + 0.45 * length)) / length                 # starts at the source, trails to +Y
        across = (xx - i + wobble) / (width * np.clip(1.15 - 0.35 * t, 0.6, 1.5))
        field = np.maximum(field, 1.0 - np.hypot(t, across))
    return field


def main():
    folder = sys.argv[1].rstrip('/\\') + '/'
    w, z, actors = g.load(folder)
    ok, _, inner = g.allowed_cells(w, actors)
    sources = pick_sources(actors, ok)
    shape = (g.SY, g.SX)
    # Streaks along the wind: noise smeared over 7 m of Y, so sand shows between the tongues of ash.
    raw = g.fbm(shape, [3, 2], 513)
    streak = np.mean([np.roll(raw, k, 0) for k in range(-3, 4)], 0)
    streak = (streak - streak.mean()) / streak.std()
    # The 1-2 m grain frays the outline into flecks.
    grain = g.fbm(shape, [2, 1], 514)
    grain = (grain - grain.mean()) / grain.std()
    noise = 0.13 * streak + 0.10 * grain + 0.45 * (g.fbm(shape, [9, 4, 2], 511) - 0.5) + 0.25 * (g.fbm(shape, [3, 2], 512) - 0.5)
    field = drifts(sources)
    ash = g.drop_small(ok & (field > 0.02) & (field + noise > 0.24), 3)
    now = {n: np.fromfile(folder + 'fresh_%s.r8' % n, np.uint8).reshape(shape).copy() for n in g.LAYERS}
    g.ORDER[:] = ['CinderAsh']
    strokes = g.strokes_for({'CinderAsh': ash})
    # Drift by drift, so emptypaint_apply.py can paint one of them as a slice.
    spots = [(g.OX + (s[0] + g.I0) * 100, g.OY + (s[1] + g.J0) * 100) for s in sources]
    nearest = lambda s: min(range(len(spots)), key=lambda k: np.hypot((s[2] + s[3]) / 2 - spots[k][0], s[1] - spots[k][1]))
    strokes.sort(key=lambda s: (nearest(s), s[1], s[2]))
    owner = [nearest(s) for s in strokes]
    drift_list = [dict(label=sources[k][2], first=owner.index(k), last=len(owner) - owner[::-1].index(k),
                       x=float(np.mean([(s[2] + s[3]) / 2 for s, o in zip(strokes, owner) if o == k])),
                       y=float(np.mean([s[1] for s, o in zip(strokes, owner) if o == k])),
                       area=round(sum((s[3] - s[2]) / 100 for s, o in zip(strokes, owner) if o == k)))
                  for k in range(len(spots)) if k in owner]
    json.dump({'strokes': strokes, 'drifts': drift_list}, open(folder + 'strokes.json', 'w'))
    for d in drift_list:
        print(d)
    for n in g.LAYERS:
        now[n][ash] = 0
    now['ScorchConcrete'][ash] = 0
    g.ALBEDO['Ash'] = (74, 58, 50)
    g.LAYERS.append('Ash')
    now['Ash'] = np.where(ash, 255, 0).astype(np.uint8)
    g.picture(now, z, folder + 'ash_plan.png')
    print('drifts', len(sources), [s[2] for s in sources])
    print('ash cells %d = %.1f%% of the ground, strokes %d' % (ash.sum(), 100 * ash.sum() / inner.sum(), len(strokes)))


if __name__ == '__main__':
    main()
