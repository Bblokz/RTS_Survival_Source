"""Brown burlap textures for the Rifle-Grenade Gunner's sandbag ring (Docs/Units/FieldKit_RifleGrenadeGunner.md).

Writes a tileable plain-weave burlap: base colour (sRGB, with dirt and sun-faded patches) and a tangent-space normal
map (OpenGL green flipped to DirectX for Unreal) to Saved/FieldKits/RifleGrenadeGunner/Sandbags. One texture tile
covers one bag (about 60 x 30 cm), so the weave reads at RTS camera distance without shimmering.
Usage: python make_burlap_textures.py
"""
from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path("D:/UE5Projects/RTS_Survival/Saved/FieldKits/RifleGrenadeGunner/Sandbags")
SIZE = 1024
THREADS = 96  # threads across one tile
RNG = np.random.default_rng(1216)


def tileable_noise(octaves):
    """Sum of random integer-frequency sine waves: tiles seamlessly."""
    v, u = np.mgrid[0:SIZE, 0:SIZE] / SIZE
    field = np.zeros((SIZE, SIZE))
    for frequency, amplitude in octaves:
        for _ in range(6):
            fu, fv = RNG.integers(-frequency, frequency + 1, 2)
            phase = RNG.uniform(0, 2 * np.pi)
            field += amplitude * np.sin(2 * np.pi * (fu * u + fv * v) + phase)
    field -= field.min()
    return field / field.max()


def weave_height():
    v, u = np.mgrid[0:SIZE, 0:SIZE] / SIZE
    pu = u * THREADS + (tileable_noise([(3, 1.0), (9, 0.4)]) - 0.5) * 0.5
    pv = v * THREADS + (tileable_noise([(4, 1.0), (11, 0.4)]) - 0.5) * 0.5
    # Warp threads run along v and weft threads along u; each rises over one crossing and dips under the next, the
    # neighbouring thread the other way round (plain weave).
    warp_profile = np.sin(np.pi * (pu % 1.0)) ** 0.6
    weft_profile = np.sin(np.pi * (pv % 1.0)) ** 0.6
    warp_rise = 0.5 + 0.5 * np.cos(np.pi * pv + np.pi * np.floor(pu))
    weft_rise = 0.5 - 0.5 * np.cos(np.pi * pu + np.pi * np.floor(pv))
    height = np.maximum(warp_profile * (0.35 + 0.65 * warp_rise), weft_profile * (0.35 + 0.65 * weft_rise))
    # Thick and thin threads, the coarse look of jute.
    height *= 0.8 + 0.2 * tileable_noise([(THREADS // 3, 1.0), (THREADS // 2, 0.5)])
    return height


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    height = weave_height()
    # Colour (sRGB): jute brown, lighter thread tops, dark gaps, earth stains and a few sun-faded patches.
    base = np.array([112, 78, 45]) / 255
    light = np.array([150, 108, 66]) / 255
    gap = np.array([52, 36, 22]) / 255
    dirt = np.array([72, 54, 36]) / 255
    t = np.clip(height, 0, 1)[..., None]
    colour = np.where(t < 0.3, gap + (base - gap) * t / 0.3, base + (light - base) * (t - 0.3) / 0.7)
    stains = tileable_noise([(3, 1.0), (7, 0.6), (17, 0.3)])
    stain_mask = np.clip((stains - 0.6) / 0.3, 0, 1)[..., None]
    colour = colour * (1 - 0.5 * stain_mask) + dirt * 0.5 * stain_mask
    faded = np.clip((tileable_noise([(2, 1.0), (5, 0.5)]) - 0.7) / 0.3, 0, 1)[..., None]
    colour = colour * (1 - 0.2 * faded) + np.array([150, 128, 98]) / 255 * 0.2 * faded
    colour *= (0.9 + 0.1 * tileable_noise([(THREADS // 4, 1.0)]))[..., None]
    srgb = np.clip(colour, 0, 1)
    Image.fromarray((srgb * 255).astype(np.uint8)).save(OUT / "T_RifleGrenadeGunner_Sandbags_D.png")
    # Normal from the weave height, wrapping at the edges so it tiles; plus soft cloth undulation.
    h = height * 2.0 + tileable_noise([(3, 1.0), (6, 0.5)]) * 6.0
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5
    normal = np.dstack([-dx, dy, np.ones_like(h)])  # DirectX: +Y down the image
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    Image.fromarray(((normal * 0.5 + 0.5) * 255).astype(np.uint8)).save(OUT / "T_RifleGrenadeGunner_Sandbags_N.png")
    print("burlap textures written to", OUT)


if __name__ == "__main__":
    main()
