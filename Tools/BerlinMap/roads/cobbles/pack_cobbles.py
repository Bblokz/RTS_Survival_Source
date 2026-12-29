"""Repaint Round 2 tiles and write UE 5.5 DDS source mip chains for Round 3."""

import os
import struct

os.environ["OPENBLAS_NUM_THREADS"] = "1"
os.environ["OMP_NUM_THREADS"] = "1"

import cv2 as cv
import numpy as np

from cobble_settings import LUMA, TIER_SET
from pack_paths import PACKED, REFERENCE
from preview import linear_to_srgb, load_maps, make_normal, mip, smooth
from r3_settings import STONE_CONTRAST

def paint(family):
    color, xy, channels, height = load_maps(REFERENCE / "out", family)
    _, ao, _, _ = np.moveaxis(channels, -1, 0)
    # R2 AO follows the shoulder profile. Use it to lift fill and flanks
    # preferentially, keeping the brightest crowns close to their R2 values.
    crown = smooth(0.69, 0.98, ao)
    luma = (color @ np.asarray(LUMA, np.float32))[..., None]
    color = luma + (color - luma) * 0.37
    target = np.float32(np.percentile(luma[crown > 0.9], 50))
    color = target + (color - target) * (0.80 + (STONE_CONTRAST - 0.80) * crown[..., None])
    color += (1 - crown[..., None]) * (target * 0.02)
    ao = 1 - 0.90 * (1 - ao)
    xy *= 0.95
    normal = make_normal(xy)
    rgba = np.concatenate((color, ao[..., None]), axis=-1)
    color_mean = rgba.mean(axis=(0, 1), dtype=np.float64).astype(np.float32)
    return rgba, normal, channels[..., 0], height, color_mean


def chain(source):
    rgba, normal, rough, height, mean = source
    rough_squared = rough ** 2
    for level in range(rgba.shape[0].bit_length()):
        color = mip(rgba, level)
        # Fade sub-stone contrast in the stored mips, allowing the road atlas
        # and its world noise to carry the broader patterns at game height.
        relief = 1 - 0.40 * smooth(1.5, 5.0, level)
        color = mean + (color - mean) * relief
        avg_normal = mip(normal, level)
        length = np.linalg.norm(avg_normal, axis=-1)
        # Toksvig-style variance term from the length of the filtered normal.
        variance = (1 - length) / np.maximum(length, 0.1)
        filtered_rough = np.sqrt(np.clip(mip(rough_squared, level) + 0.35 * variance, 0, 1))
        normal_fade = 1 - 0.15 * smooth(1.5, 5.0, level)
        data = np.dstack((avg_normal[..., :2] * (0.5 * normal_fade) + 0.5,
                          filtered_rough, mip(height, level)))
        yield color, data


def dds_header(size, levels, srgb):
    # DX10 header with uncompressed R8G8B8A8 source. UE imports every mip and
    # applies its own BC compression in the test package.
    header = [124, 0x2100F, size, size, size * 4, 0, levels, *([0] * 11),
              32, 4, int.from_bytes(b"DX10", "little"), 0, 0, 0, 0, 0,
              0x401008, 0, 0, 0, 0]
    dx10 = [29 if srgb else 28, 3, 0, 1, 1]
    return b"DDS " + struct.pack("<36I", *(header + dx10))


def quantize(image, srgb=False):
    if srgb:
        image = np.dstack((linear_to_srgb(image[..., :3]), image[..., 3]))
    return np.rint(np.clip(image, 0, 1) * 255).astype(np.uint8)


def main():
    cv.setNumThreads(1)
    PACKED.mkdir(parents=True, exist_ok=True)
    for family in TIER_SET:
        source = paint(family)
        size = source[0].shape[0]
        with (PACKED / f"T_Cobble_{family}_CA.dds").open("wb") as color, \
                (PACKED / f"T_Cobble_{family}_NRH.dds").open("wb") as data:
            color.write(dds_header(size, size.bit_length(), True))
            data.write(dds_header(size, size.bit_length(), False))
            for rgba, nrh in chain(source):
                color.write(quantize(rgba, srgb=True).tobytes())
                data.write(quantize(nrh).tobytes())
        print(f"{family} packed RGBA mip chains, {size.bit_length()} levels")


if __name__ == "__main__":
    main()
