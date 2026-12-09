"""Rocket scenes shared by ReloadingRockets_<V> (blue hex) and CancelJagdpantherRockets_<V> (red hex, cancel cross):
the game's Jagdpanther rocket SM_JagdPantherRocket (T_JagdpantherRocket_* textures; nose = mesh +X)."""
import math
import game_mesh as GM
import mesh_scenes as S
import pbr_icon_lib as L


def rocket(i, size, loc, rot):
    return S.piece("SM_JagdPantherRocket", size, loc, rot)


def scene_a(hexname, arrows=True):
    """Three rockets fanned, noses up-right, in front of a reload cycle."""
    objs = []
    for i, (z, s, x) in enumerate(((1.75, 2.6, 0.15), (1.05, 2.9, 0.0), (0.4, 2.6, -0.15))):
        objs += S.objs_of(rocket(i, s, (x, -0.15 * i, z), (0, -28, 0)))
    if arrows:
        r = S.cycle_arrows("Cycle", 1.75, 0.26, S.accent(hexname), gap=40, start=30, depth=0.14, loc=(0, 0.9, 1.1),
                           rot=(90, 0, 0))
        objs += S.objs_of(r)
    return S.frame(objs, az=0, el=6, lens=60)


def scene_b(hexname, arrows=True):
    """A stacked pyramid of six rockets (ammo stack) seen from the nose side, an orange arc arrow over the stack."""
    objs = []
    rows = ((3, 0.0), (2, 0.29), (1, 0.58))
    for r, (n, z) in enumerate(rows):
        for k in range(n):
            y = (k - (n - 1) / 2) * 0.33
            objs += S.objs_of(rocket(r * 3 + k, 2.4, (0.0, y, 0.15 + z), (0, 0, 0)))
    if arrows:
        a = S.arrow_curved("Arc", 0.95, 0.22, 165, 15, 0.42, 0.62, S.accent(hexname), depth=0.12, loc=(0.2, 0, 1.0),
                           rot=(90, 0, 0))
        objs.append(a)
    return S.frame(objs, az=55, el=22, lens=60)


def scene_c(hexname, arrows=True):
    """One big rocket, level, nose coming at the viewer (strong perspective, fins behind), an orange arc arrow ringing
    its body behind the warhead (reload)."""
    objs = S.objs_of(rocket(0, 3.6, (0, 0, 1.0), (0, 0, 0)))
    if arrows:
        a = S.arrow_curved("Wrap", 0.5, 0.15, 120, 400, 0.3, 0.46, S.accent(hexname), depth=0.1,
                           loc=(-0.35, 0.0, 1.0), rot=(0, 90, 0))
        objs.append(a)
    return S.frame(objs, az=58, el=16, lens=38)
