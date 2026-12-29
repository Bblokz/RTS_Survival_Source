"""Relief for the two older stone sets, so that they fit M_ParisRuinRelief. Their colour pictures stay as they are.   python look_stone_textures.py
  T_ParisStoneRelief_{Core_D,N,S,Rubble_N}   Arc de Triomphe and Invalides: arcinvalides/pai_textures_gen.py runs again with the same seeds, joints and stones are read out of it
  T_ParisLmkRelief_{N,S,Rubble_N}     landmarks: from the pictures of the Berlin kit they show (Saved/Berlin/ruinkit_textures)
Packing: look_textures.py."""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / 'arcinvalides'), str(HERE)]
import look_textures as K  # noqa: E402
import pai_textures_gen as S  # noqa: E402

T, ss, fn, F32, PXM = K.T, K.ss, K.fn, K.F32, K.PXM


def listen(module, name, store):
    f = getattr(module, name)

    def g(*a, **k):
        r = f(*a, **k)
        store.append((a, r))
        return r
    setattr(module, name, g)
    return lambda: setattr(module, name, f)


def stone():
    steps, blocks = [], []
    undo = [listen(S, 'ss', steps), listen(S, 'ashlar', blocks)]
    face, _ = S.make_face()
    joint_arg, pits, crust = steps[0][0][2], steps[1][1], steps[2][1]
    for u in undo:
        u()
    old = np.asarray(Image.open(S.OUT / 'T_ParisStone_Face_D.png').convert('RGB'), F32) / 255
    print('same face picture as the asset: worst mean difference %.4f' % np.abs(old - T.to_u8(face) / 255.0).mean())
    rng = np.random.default_rng(77)
    dj, bid = joint_arg * PXM, blocks[0][1][0]
    H = -0.026 * (1 - ss(0.0, 0.026, dj)) - 0.010 * (1 - ss(0.01, 0.09, dj)) + 0.0016 * fn(rng, 24, 140) + 0.0009 * fn(rng, 200, 800, 0.2) - 0.008 * pits
    # the broken stone is new in colour too: the first one was round cobbles
    core, _, C, core_rough, plane = K.rubble_stone(rng, np.mod(K.V, 8.0), 8.0, 30)
    core = K.as_before(core, 'Core', np.ones(C.shape, bool), S.OUT / 'T_ParisStone_Core_D.png', stone=False)
    fn_, cn = K.slopes(H, K.tilt(rng, 128, bid, 0.030)), K.slopes(C, plane)
    K.save('T_ParisStoneRelief_Core_D', core, K.cavity(C))
    K.save('T_ParisStoneRelief_N', K.xy(fn_), K.xy(cn))
    K.save('T_ParisStoneRelief_S', np.clip(0.84 + 0.10 * (1 - ss(0, 0.02, dj)) - 0.05 * crust, 0, 1), K.cavity(H), core_rough, K.cavity(C))
    rubble(S.OUT / 'T_ParisStone_Rubble_D.png', 'T_ParisStoneRelief_Rubble_N')


def rubble(path, name, tile=3.0):
    """The old rubble picture keeps an equalised height in alpha: good for slopes, about 12 cm from low to high."""
    h = np.asarray(Image.open(path), F32)[..., 3] / 255
    H = 0.12 * T.blur(h, 1.0)
    deep = 0.5 * np.clip((T.blur(H, 6) - H) * 45, 0, 1) + 0.5 * np.clip((T.blur(H, 20) - H) * 30, 0, 1)
    K.save(name, K.xy(K.slopes(H, None, tile / K.N)), np.clip(1.05 - deep, 0.15, 1), 0.90 + 0 * H)


def landmarks():
    B = HERE.parents[3] / 'Saved' / 'Berlin' / 'ruinkit_textures'
    nrm = np.asarray(Image.open(B / 'T_BerlinRuin_N.png'), F32) / 255
    brick = np.asarray(Image.open(B / 'T_BerlinRuin_Brick_D.png'), F32)[..., 3] / 255
    lum = (np.asarray(Image.open(B / 'T_BerlinRuin_Plaster_D.png').convert('RGB'), F32) / 255).mean(-1)
    dirt = np.clip(1.0 - 3.0 * np.clip(T.blur(lum, 12) - lum, 0, 0.25), 0.3, 1)
    K.save('T_ParisLmkRelief_N', nrm[..., 2:4], nrm[..., 0:2])
    K.save('T_ParisLmkRelief_S', 0.86 + 0 * lum, dirt, 0.80 + 0.15 * (1 - brick), np.clip(0.25 + 0.75 * brick, 0, 1))
    rubble(B / 'T_BerlinRuin_Rubble_D.png', 'T_ParisLmkRelief_Rubble_N')


if __name__ == '__main__':
    stone()
    landmarks()
