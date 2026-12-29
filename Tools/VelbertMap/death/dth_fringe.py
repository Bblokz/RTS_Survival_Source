"""Round 8: T_VEL_DTH_Fringe, the noise of the skin's harmless edge, baked once so that the shader only reads it. One 16 m tile without seams, 512 px.
R how far the fringe reaches (long fingers and short bays), G loose islands, B fine fray. Each channel uses the whole range 0 to 1, evenly spread, so thresholds are shares of the ground.

    python dth_fringe.py            writes V:/RR_Velbert/death/textures/T_VEL_DTH_Fringe.png
"""
import numpy as np
from PIL import Image

SIZE, OUT = 512, "V:/RR_Velbert/death/textures/T_VEL_DTH_Fringe.png"


def band(seed, waves, spread):
    """Seamless noise: only whole waves per tile, most of them near `waves`."""
    k = np.fft.fftfreq(SIZE, 1 / SIZE)
    r = np.hypot(*np.meshgrid(k, k))
    ring = np.exp(-(np.log(np.maximum(r, .5) / waves) / spread) ** 2)
    phase = np.random.default_rng(seed).uniform(0, 2 * np.pi, (SIZE, SIZE))
    return np.fft.ifft2(ring * np.exp(1j * phase)).real


def even(a):
    """Ranks: every value is equally common."""
    out = np.empty(a.size)
    out[np.argsort(a.ravel())] = np.linspace(0, 1, a.size)
    return out.reshape(a.shape)


def unit(a):
    return (a - a.mean()) / a.std()


def channels():
    # Fingers: the thin lines where one noise crosses zero, bent by a wide one.
    lines = -np.abs(unit(band(5, 5, .35)))
    fringe = even(unit(lines) + .55 * unit(band(6, 9, .4)) + .25 * unit(band(7, 22, .4)))
    islands = even(unit(band(8, 11, .3)) + .35 * unit(band(9, 26, .4)))
    fray = even(unit(band(10, 45, .5)) + .5 * unit(band(11, 110, .4)))
    return np.stack([fringe, islands, fray], -1)


if __name__ == "__main__":
    Image.fromarray(np.round(channels() * 255).astype(np.uint8)).save(OUT)
    print("wrote", OUT)
