"""Rasterize the Crawler graft from cut_grafts.build() into Merge UI textures."""

import argparse
import importlib.util
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageOps


SIZE = 128
IVORY = (255, 231, 181, 255)
BASE = "T_PDMerge_"
OUTPUTS = ("Merge", "BreachFan", "BreachFan_Trial", "BreachFan_Spent",
           "Tripwire", "Tripwire_Trial", "Tripwire_Spent", "Barred")


def load_geometry(sample):
    if sample is not None:
        return json.loads(sample.read_text(encoding="utf-8"))["geometry"]
    cutter_path = Path(__file__).resolve().parents[1] / "cut_grafts.py"
    spec = importlib.util.spec_from_file_location("merge_icon_cutter", cutter_path)
    cutter = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(cutter)
    _, imported_levels = cutter.build()
    return imported_levels[0]


def unit(vector):
    values = np.asarray(vector, dtype=np.float64)
    return values / np.linalg.norm(values, axis=-1, keepdims=True).clip(min=1e-10)


def project(positions):
    toward_view = unit([0.82, -0.54, 0.39])
    right = unit(np.cross([0, 0, 1], toward_view))
    up = unit(np.cross(toward_view, right))
    plane = np.column_stack((positions @ right, positions @ -up))
    plane -= (plane.max(axis=0) + plane.min(axis=0)) * 0.5
    pixel_span = np.array([207.0, 186.0])
    scale = np.min(pixel_span / np.ptp(plane, axis=0))
    return plane * scale + 128, positions @ toward_view, toward_view


def triangle_samples(vertices):
    origin, middle, last = vertices
    left, top = np.floor(vertices.min(axis=0)).astype(int)
    right, bottom = np.ceil(vertices.max(axis=0)).astype(int) + 1
    xx, yy = np.meshgrid(np.arange(left, right) + 0.5, np.arange(top, bottom) + 0.5)
    one, two = middle - origin, last - origin
    determinant = one[0] * two[1] - two[0] * one[1]
    if abs(determinant) < 1e-8:
        return None
    x, y = xx - origin[0], yy - origin[1]
    beta = (two[1] * x - two[0] * y) / determinant
    gamma = (one[0] * y - one[1] * x) / determinant
    return (slice(top, bottom), slice(left, right)), np.stack((1 - beta - gamma, beta, gamma), axis=-1)


def shade(slot, normals, mask, points, view):
    light = unit([0.28, -0.72, 0.80])
    diffuse = np.maximum(0, normals @ light)
    if slot == 1:
        facing = np.clip(normals @ view, 0, 1)
        edge = (1 - facing) ** 2.6
        # A warm centre and pale grazing highlight distinguish the specimen glass at card scale.
        ember = np.exp(-((points[:, 1] + 1.5) / 8.0) ** 2) * (0.25 + 0.75 * facing)
        return (np.array([105, 23, 55]) * (0.55 + 0.45 * diffuse[:, None])
                + ember[:, None] * [90, 14, 11] + edge[:, None] * [116, 113, 141])
    claw = np.clip(mask[:, 0] + mask[:, 1], 0, 1)
    base = np.array([109, 65, 110]) + claw[:, None] * [106, 113, 45]
    return base * (0.43 + 0.57 * diffuse[:, None]) + (1 - np.abs(normals @ view))[:, None] * [33, 25, 30]


def render(geometry):
    positions = np.asarray(geometry["p"])
    normals = np.asarray(geometry["n"])
    colors = np.asarray(geometry["c"])
    plane, depth, view = project(positions)
    zbuffer = np.full((256, 256), -np.inf)
    rgba = np.zeros((256, 256, 4), dtype=np.uint8)
    for triangle, slot in zip(geometry["t"], geometry["s"]):
        samples = triangle_samples(plane[triangle])
        if samples is None:
            continue
        window, weights = samples
        z = weights @ depth[triangle]
        visible = np.all(weights >= -1e-7, axis=-1) & (z > zbuffer[window])
        if visible.any():
            blend = weights[visible]
            rgb = shade(slot, unit(blend @ normals[triangle]), blend @ colors[triangle],
                        blend @ positions[triangle], view)
            rgba[window][visible, :3] = np.uint8(rgb.clip(0, 255))
            rgba[window][visible, 3] = 255
            zbuffer[window][visible] = z[visible]
    image = Image.fromarray(rgba, "RGBA")
    bounds = image.getbbox()
    if bounds is None or min(bounds[0], bounds[1], 256 - bounds[2], 256 - bounds[3]) < 8:
        raise ValueError("Graft render must be visible and padded.")
    return ImageOps.contain(image.crop(bounds), (94, 75), method=Image.Resampling.LANCZOS)


def make_icon(donor, name):
    icon = Image.new("RGBA", (SIZE, SIZE))
    if name.endswith("_Spent"):
        from PIL import ImageChops

        mask = donor.getchannel("A")
        contour = ImageChops.subtract(mask.filter(ImageFilter.MaxFilter(5)), mask.filter(ImageFilter.MinFilter(3)))
        donor = Image.new("RGBA", donor.size, (211, 186, 218))
        donor.putalpha(contour)
    icon.alpha_composite(donor, ((SIZE - donor.width) // 2, 8 + (75 - donor.height) // 2))
    draw = ImageDraw.Draw(icon)
    if name in ("Merge", "Barred"):
        draw.line([(28, 94), (46, 111), (59, 104), (64, 112)], fill=IVORY, width=6, joint="curve")
        draw.line([(100, 94), (82, 111), (69, 104), (64, 112)], fill=IVORY, width=6, joint="curve")
    elif name.startswith("BreachFan"):
        for endpoint in [(40, 110), (64, 116), (88, 110)]:
            draw.line([(64, 90), endpoint], fill=IVORY, width=5)
    else:
        draw.line([(31, 112), (97, 91)], fill=IVORY, width=5)
        for x, y in [(31, 112), (97, 91)]:
            draw.ellipse((x - 5, y - 5, x + 5, y + 5), outline=IVORY, width=3)
    if name.endswith("_Trial"):
        draw.line([(102, 10), (110, 22), (118, 10)], fill=IVORY, width=5, joint="curve")
    elif name.endswith("_Spent"):
        draw.ellipse((101, 9, 119, 27), outline=IVORY, width=4)
    elif name == "Barred":
        draw.line([(21, 107), (109, 15)], fill=(37, 19, 37, 255), width=16)
        draw.line([(21, 107), (109, 15)], fill=(255, 155, 123, 255), width=8)
    return icon


def comparison_sheet(icons):
    sheet = Image.new("RGB", (4 * 232, 2 * 163), (27, 24, 35))
    draw = ImageDraw.Draw(sheet)
    for index, (name, icon) in enumerate(icons.items()):
        x, y = (index % 4) * 232, (index // 4) * 163
        draw.text((x + 9, y + 5), name.replace("_", " "), fill=IVORY[:3])
        for offset, size, drop in [(8, 128, 0), (150, 48, 0), (158, 32, 54)]:
            position = (x + offset, y + 23 + drop)
            draw.rectangle((position[0], position[1], position[0] + size, position[1] + size),
                           fill=(43, 36, 54), outline=(79, 68, 96))
            scaled = icon.resize((size, size), Image.Resampling.LANCZOS)
            sheet.paste(scaled, position, scaled)
    return sheet


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--sample", type=Path, help="Frozen close geometry produced by cut_grafts.build()")
    args = parser.parse_args()
    donor = render(load_geometry(args.sample))
    icons = {name: make_icon(donor, name) for name in OUTPUTS}
    args.output.mkdir(parents=True, exist_ok=True)
    for name, icon in icons.items():
        icon.save(args.output / (BASE + name + ".png"))
    comparison_sheet(icons).save(args.output / "comparison.png")


if __name__ == "__main__":
    main()
