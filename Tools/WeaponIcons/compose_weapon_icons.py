"""Turns the cut-out renders of render_weapon_icons.py into 198 x 90 weapon UI icons in the existing look:
vehicle weapons on the grey vignette of the WpUI_* icons, infantry weapons on the dark vignette of T_WeaponUI_*.
The background values are sampled from those icons (centre, edge midpoints, corners).

    python compose_weapon_icons.py <jobs.json>
Writes Saved/WeaponIcons/icons/T_WeaponUI_<name>.png and Saved/WeaponIcons/icons_sheet.png (contact sheet).
"""
import json
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path("D:/UE5Projects/RTS_Survival/Saved/WeaponIcons")
RENDERS = ROOT / "renders"
ICONS = ROOT / "icons"
JOBS_FILE = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "jobs.json"
WIDTH, HEIGHT = 198, 90
SUPERSAMPLE = 4
# (corner, centre) grey levels and how much the vignette falls off across (x, y), from the existing icons.
BACKGROUNDS = {
    "vehicle": (62, 93),
    "infantry": (16, 42),
}
HORIZONTAL_FALLOFF = 0.87
VERTICAL_FALLOFF = 0.23
# Fraction of the icon the weapon may fill; vehicle icons are tight close-ups, infantry weapons sit with a margin.
FILL = {"vehicle": 0.98, "infantry": 0.9}
CONTRAST = 1.12


def background(kind):
    corner, centre = BACKGROUNDS[kind]
    width, height = WIDTH * SUPERSAMPLE, HEIGHT * SUPERSAMPLE
    image = Image.new("L", (width, height))
    pixels = image.load()
    for y in range(height):
        dy = (y - height / 2) / (height / 2)
        for x in range(width):
            dx = (x - width / 2) / (width / 2)
            weight = max(0.0, 1.0 - HORIZONTAL_FALLOFF * dx * dx) * (1.0 - VERTICAL_FALLOFF * dy * dy)
            pixels[x, y] = int(corner + (centre - corner) * weight)
    return Image.merge("RGBA", (image, image, image, Image.new("L", image.size, 255)))


def load_cutout(name):
    colour = Image.open(RENDERS / f"{name}_color.png").convert("RGB")
    # The HDR pass's alpha is 0 where the weapon covers the pixel and 255 on the empty background.
    coverage = ImageChops.invert(Image.open(RENDERS / f"{name}_mask.png").convert("RGBA").getchannel("A"))
    coverage = coverage.resize(colour.size).filter(ImageFilter.GaussianBlur(0.6))
    colour = Image.eval(colour, lambda v: max(0, min(255, int((v - 110) * CONTRAST + 118))))
    cutout = colour.copy()
    cutout.putalpha(coverage)
    box = coverage.point(lambda v: 255 if v > 24 else 0).getbbox()
    return cutout.crop(box) if box else None


def place(canvas, cutout, kind, job):
    width, height = canvas.size
    fill = job.get("fill", FILL[kind])
    scale = min(width * fill / cutout.width, height * fill / cutout.height)
    # A long gun fits by width; "zoom" > 1 crops into the muzzle end like the vehicle close-ups.
    scale *= job.get("zoom", 1.0)
    resized = cutout.resize((max(1, int(cutout.width * scale)), max(1, int(cutout.height * scale))), Image.LANCZOS)
    anchor_x = job.get("anchor_x", 0.5)
    left = int((width - resized.width) * anchor_x)
    # Zoomed-in vehicles crop top and bottom; anchor_y < 0.5 keeps more of the upper part (the gun).
    top = int((height - resized.height) * job.get("anchor_y", 0.5))
    shadow = Image.new("RGBA", resized.size, (0, 0, 0, 0))
    shadow.putalpha(resized.getchannel("A").filter(ImageFilter.GaussianBlur(5 * SUPERSAMPLE)).point(
        lambda v: int(v * 0.45)))
    canvas.alpha_composite(shadow, (left + 2 * SUPERSAMPLE, top + 3 * SUPERSAMPLE))
    canvas.alpha_composite(resized, (left, top))


def compose(job):
    cutout = load_cutout(job["name"])
    if cutout is None:
        return None
    canvas = background(job.get("kind", "vehicle"))
    place(canvas, cutout, job.get("kind", "vehicle"), job)
    return canvas.resize((WIDTH, HEIGHT), Image.LANCZOS)


def main():
    ICONS.mkdir(parents=True, exist_ok=True)
    data = json.loads(JOBS_FILE.read_text())
    jobs = data if isinstance(data, list) else data["jobs"]
    done = []
    for job in jobs:
        if not (RENDERS / f"{job['name']}_color.png").exists():
            print("missing render", job["name"])
            continue
        icon = compose(job)
        if icon is None:
            print("empty render", job["name"])
            continue
        icon.save(ICONS / f"T_WeaponUI_{job['name']}.png")
        done.append((job["name"], icon))
    columns = 6
    rows = (len(done) + columns - 1) // columns
    sheet = Image.new("RGBA", (columns * (WIDTH + 12) + 12, rows * (HEIGHT + 26) + 12), (34, 34, 38, 255))
    draw = ImageDraw.Draw(sheet)
    for index, (name, icon) in enumerate(done):
        x = 12 + (index % columns) * (WIDTH + 12)
        y = 12 + (index // columns) * (HEIGHT + 26)
        sheet.alpha_composite(icon, (x, y))
        draw.text((x, y + HEIGHT + 3), name[:32], fill=(225, 225, 225, 255))
    sheet.save(ROOT / "icons_sheet.png")
    print("composed", len(done), "of", len(jobs))


if __name__ == "__main__":
    main()
