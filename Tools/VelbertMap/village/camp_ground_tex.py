"""Decal pictures of the start camp in the 4 x 4 layout of M_BerlinRubbleDecal: T_VEL_CampGround_BCO (colour, opacity) and _NRS (normal xy, roughness, piece mask) -> V:/RR_Velbert/village/tex
    python camp_ground_tex.py        cells: 0-2 trodden path (three pieces that lie over each other by a third), 3-4 place where a tent stood, 5 pair of wheel ruts
Noise and channel layout as in the yard decals of the package workshop (tex_gen.py, tex_decals.py). The height of a cell is the long side of the decal."""
import json
import sys

import numpy as np
from PIL import Image

sys.dont_write_bytecode = True
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop')
from tex_gen import blur, fbm, mix, rgb, step  # noqa: E402

OUT, N = 'V:/RR_Velbert/village/tex/', 512
Y, X = np.meshgrid(np.linspace(-1, 1, N), np.linspace(-1, 1, N), indexing='ij')


def cell(col, a, h, rough, piece):
    a = np.clip(a, 0, 1) * step(1.0, .93, np.maximum(np.abs(X), np.abs(Y)))
    gx, gy = np.gradient(blur(h, .7), axis=1), np.gradient(blur(h, .7), axis=0)
    n = np.stack([-gx, -gy, np.ones_like(gx)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return np.dstack([np.clip(col, 0, 1), a]), np.dstack([n[..., :2] * .5 + .5, np.clip(rough, 0, 1), np.clip(piece, 0, 1)])


def long_noise(seed, k=4):
    """Noise for a cell that is four times as long as it is wide: squeezed, so that it is round on the ground."""
    f = fbm(N, k * 4, seed, 5)
    return f[:, np.linspace(0, N // 4 - 1, N).astype(int)]


def path(seed):
    """Brown earth trodden by boots, hardly darker than the heath: soft sides, tufts left standing, both ends run out over a third of the length."""
    f, g = long_noise(seed, 3), long_noise(seed + 1, 14)
    mid = .10 * np.sin(np.pi * Y * 1.5 + seed) * step(1.0, .5, np.abs(Y))
    d = np.abs(X - mid) + .55 * (f - .5)
    core, side = step(.42, .12, d), step(.86, .30, d)
    tufts = step(.56, .68, long_noise(seed + 2, 8)) * (1 - .75 * core)
    steps_ = step(.58, .66, long_noise(seed + 3, 10)) * core
    ends = step(1.0, .36, np.abs(Y) + .22 * (f - .5))
    col = mix(mix(rgb(46, 36, 26), rgb(72, 57, 41), g), rgb(38, 30, 23), .6 * steps_)
    return cell(col, (.58 * side + .36 * core) * (1 - .7 * tufts) * ends, 5 * f + 3 * g - 3 * steps_, .97 - .16 * g - .30 * steps_ - .14 * step(.5, .7, f) * core, core * (1 - tufts))


def tent(seed):
    """Grass pressed flat and yellow under a tent for weeks: ragged rectangle, the rain ditch round it, four peg holes with trodden earth, a bare place at the door."""
    f, g = fbm(N, 7, seed, 5), fbm(N, 70, seed + 1, 4)
    blades = np.zeros((N, N))
    for t in (.4, 1.3, 2.2):                                                                 # straw lies in three directions
        u, v = X * np.cos(t) + Y * np.sin(t), -X * np.sin(t) + Y * np.cos(t)
        n = fbm(N, 90, seed + int(t * 10), 3)
        blades = np.maximum(blades, n[(np.clip(v * .12 + .5, 0, 1) * (N - 1)).astype(int), (np.clip(u * .5 + .5, 0, 1) * (N - 1)).astype(int)])
    e = np.maximum(np.abs(X) / .72, np.abs(Y) / .76) + .20 * (f - .5) + .06 * (g - .5)
    bed = step(1.02, .90, e)
    ditch = step(.075, .03, np.abs(e - 1.09)) * step(.34, .52, fbm(N, 5, seed + 5, 4)) * (1 - step(.30, .20, np.abs(X)) * (Y > 0))
    door = step(.52, .10, np.hypot(X / .8, Y - .80) + .4 * (f - .5))
    bare = step(.60, .70, fbm(N, 9, seed + 6, 4)) * bed
    holes, ring = np.zeros((N, N)), np.zeros((N, N))
    for x, y in ((-.86, -.88), (.86, -.88), (-.86, .88), (.86, .88)):
        r = np.hypot(X - x, Y - y) + .05 * (g - .5)
        holes, ring = np.maximum(holes, step(.035, .02, r)), np.maximum(ring, step(.09, .05, r))
    straw = mix(rgb(78, 70, 50), rgb(112, 101, 72), step(.35, .75, blades))
    col = mix(straw, rgb(70, 57, 43), np.clip(.75 * bare + door, 0, 1))
    col = mix(mix(col, rgb(46, 37, 29), np.maximum(ditch, ring)), rgb(20, 16, 13), holes)
    a = np.maximum.reduce([bed * (.62 + .22 * (g - .5)), .65 * door, .70 * ditch, .7 * ring, holes])
    return cell(col, a, 3 * blades + 2 * g - 5 * ditch - 7 * holes - 1.5 * bare, .97 - .10 * g - .22 * step(.35, .75, blades) * bed - .25 * np.maximum(ditch, ring), bed * (1 - bare))


def ruts(seed):
    """One lorry in soft ground: two wheel tracks 1.8 m apart with pressed-up edges, the grass between them stands."""
    f, g = long_noise(seed, 3), long_noise(seed + 1, 14)
    x = np.abs(X + .02 * np.sin(Y * np.pi * 1.5)) - .52
    lane = step(.17, .09, np.abs(x) + .10 * (f - .5))
    lip = step(.10, .15, np.abs(x)) * step(.27, .17, np.abs(x) + .10 * (f - .5))
    bars = step(.35, .5, np.abs(((Y * 26 + np.abs(x) * 10) % 1) - .5) * 2) * step(.42, .58, long_noise(seed + 2, 5))
    ends = step(1.0, .36, np.abs(Y) + .16 * (f - .5))
    col = mix(mix(rgb(78, 64, 48), rgb(94, 77, 57), g), rgb(50, 40, 31), lane * (.95 - .45 * bars))
    return cell(col, (.82 * lane + .42 * lip * (.4 + g)) * ends, lane * (-6 + 3.5 * bars) + 4.5 * lip + 2 * g, .95 - .14 * g - .36 * lane * (1 - bars), lane)


if __name__ == '__main__':
    C = [path(601), path(612), path(623), tent(701), tent(713), ruts(801)]
    empty = (np.dstack([np.full((N, N, 3), .25), np.zeros((N, N))]), np.dstack([np.full((N, N, 2), .5), np.full((N, N), .9), np.zeros((N, N))]))
    C += [empty] * (16 - len(C))
    b, n = [np.vstack([np.hstack([C[r * 4 + c][i] for c in range(4)]) for r in range(4)]) for i in (0, 1)]
    for key, q in (('BCO', b), ('NRS', n)):
        Image.fromarray((q * 255 + .5).clip(0, 255).astype(np.uint8), 'RGBA').save(OUT + 'T_VEL_CampGround_%s.png' % key)
    # the used part once more as an ordinary set for pbr_gate.py
    b, n = np.vstack([np.hstack([c[0] for c in C[:3]]), np.hstack([c[0] for c in C[3:6]])]), np.vstack([np.hstack([c[1] for c in C[:3]]), np.hstack([c[1] for c in C[3:6]])])
    xy = n[..., :2] * 2 - 1
    im = dict(BC=b[..., :3], N=np.dstack([n[..., :2], np.sqrt(np.clip(1 - (xy ** 2).sum(-1), 0, 1)) * .5 + .5]), ORM=np.dstack([np.ones(b.shape[:2]), n[..., 2], np.zeros(b.shape[:2])]))
    for k, q in im.items():
        Image.fromarray((q * 255 + .5).clip(0, 255).astype(np.uint8)).save(OUT + 'gate_CampGround_%s.png' % k)
    json.dump([dict(name='VEL_CampGround', base=OUT + 'gate_CampGround_BC.png', normal=OUT + 'gate_CampGround_N.png', orm=OUT + 'gate_CampGround_ORM.png', has_metal=False)], open(OUT + 'set_ground.json', 'w'))
