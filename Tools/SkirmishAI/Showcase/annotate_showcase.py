"""Labels and lays out the pictures of a skirmish base showcase run (-SkirmishBaseShowcase).

Usage: python annotate_showcase.py <showcase folder>

For every checkpoint JSON in the folder it writes, per AI player:
  <checkpoint>_P<n>_top[_wide]_labels.png  the top-down pictures with every structure marked and named;
  sheet_<checkpoint>_P<n>.png       all views of that checkpoint on one sheet;
and once per player timeline_P<n>.png: the labelled top-down pictures of all checkpoints side by side.
"""
import glob
import json
import math
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFont

SHEET_TILE_WIDTH = 800
TIMELINE_TILE_WIDTH = 960
MARKER_RADIUS = 7
LABEL_PADDING = 2
# Text sizes are for a 1920 pixel wide picture and scale with it.
REFERENCE_WIDTH = 1920.0


def scaled(size, image):
    return max(12, int(round(size * image.width / REFERENCE_WIDTH)))

# Colour per kind of structure, matched on the cleaned class name.
KIND_COLOURS = [
    (re.compile(r"HQ|Headquarter", re.I), (255, 215, 0)),
    (re.compile(r"Refinery|Depot|Harvest|Crane|Fuel|Storage|Supply", re.I), (80, 200, 255)),
    (re.compile(r"Barrack|Factory|Assembly|Yard|Research|Airfield|AirDrop|Tower|Pad", re.I), (120, 255, 120)),
    (re.compile(r"Bunker|Pit|Bofors|Flak|Gun|MG|Mortar|AT|Trench|Wall|Wire|Hedgehog", re.I), (255, 90, 90)),
]
DEFAULT_COLOUR = (230, 230, 230)
TRUCK_COLOUR = (200, 140, 255)


def load_font(size):
    for name in ("arialbd.ttf", "arial.ttf", "DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def clean_name(structure):
    name = structure["class"]
    name = re.sub(r"_C$", "", name)
    name = re.sub(r"^(BP_|Rus_|Ger_)", "", name)
    name = re.sub(r"^(BXP_|Building_|Vehicle_)", "", name)
    return name


# The AI's wall ring pieces: drawn by the wall pictures (sheet_walls_*), never labelled one by one.
WALL_CLASS = re.compile(r"Building_(Wall|WallFlag|WallLeftConnection|GateWired)_Soviet")


def is_wall_piece(structure):
    return bool(WALL_CLASS.search(structure["class"]))


def colour_for(structure, label):
    if structure["kind"] == "nomadic":
        return TRUCK_COLOUR
    for pattern, colour in KIND_COLOURS:
        if pattern.search(label):
            return colour
    return DEFAULT_COLOUR


def project_top_down(shot, width, height, location):
    """Pixel of a world location in a straight-down picture: screen up is world +X, screen right is world +Y."""
    camera_x, camera_y, camera_z = shot["camera_at"]
    depth = camera_z - location[2]
    if depth <= 0:
        return None
    focal = (width / 2.0) / math.tan(math.radians(shot["fov"] / 2.0))
    pixel_x = width / 2.0 + focal * (location[1] - camera_y) / depth
    pixel_y = height / 2.0 - focal * (location[0] - camera_x) / depth
    return pixel_x, pixel_y


def draw_label(draw, font, at, text, colour):
    x, y = at
    draw.ellipse([x - MARKER_RADIUS, y - MARKER_RADIUS, x + MARKER_RADIUS, y + MARKER_RADIUS],
                 outline=(0, 0, 0), fill=colour, width=2)
    text_at = (x + MARKER_RADIUS + 3, y - font.size * 0.6)
    left, top, right, bottom = draw.textbbox(text_at, text, font=font)
    draw.rectangle([left - LABEL_PADDING, top - LABEL_PADDING, right + LABEL_PADDING, bottom + LABEL_PADDING],
                   fill=(0, 0, 0))
    draw.text(text_at, text, font=font, fill=colour)


def label_top_down(folder, checkpoint, shot, player):
    path = os.path.join(folder, shot["file"])
    if not os.path.exists(path):
        return None
    image = Image.open(path).convert("RGB")
    draw = ImageDraw.Draw(image)
    font = load_font(scaled(22, image))
    title_font = load_font(scaled(32, image))
    for structure in player["structures"]:
        if is_wall_piece(structure):
            continue
        label = clean_name(structure)
        if structure["kind"] == "nomadic" and structure["status"] == "truck":
            label += " (truck)"
        pixel = project_top_down(shot, image.width, image.height, structure["at"])
        if pixel is None or not (0 <= pixel[0] < image.width and 0 <= pixel[1] < image.height):
            continue
        draw_label(draw, font, pixel, label, colour_for(structure, label))
    title = "{}  P{} {}  {} structures  game {}s  (north up)".format(
        checkpoint["map"], player["player"], player["personality"].split("::")[-1], len(player["structures"]),
        checkpoint["game_seconds"])
    draw.rectangle([0, 0, image.width, scaled(46, image)], fill=(0, 0, 0))
    draw.text((10, 5), title, font=title_font, fill=(255, 255, 255))
    out_path = path.replace(".png", "_labels.png")
    image.save(out_path)
    return out_path


def draw_numbered(draw, font, at, number, colour):
    x, y = at
    radius = int(font.size * 0.75)
    draw.ellipse([x - radius, y - radius, x + radius, y + radius], outline=(0, 0, 0), fill=colour, width=2)
    text = str(number)
    left, top, right, bottom = draw.textbbox((0, 0), text, font=font)
    draw.text((x - (right - left) / 2.0, y - (bottom - top) / 2.0 - top), text, font=font, fill=(0, 0, 0))


def label_numbered(folder, checkpoint, shot, players, title):
    """A wide picture: one number per kind of structure, named in a legend, so far-flung outposts stay readable."""
    path = os.path.join(folder, shot["file"])
    image = Image.open(path).convert("RGB")
    draw = ImageDraw.Draw(image)
    font = load_font(scaled(18, image))
    legend_font = load_font(scaled(26, image))
    kinds = {}
    off_image = 0
    for player in players:
        for structure in player["structures"]:
            if is_wall_piece(structure):
                continue
            label = clean_name(structure) + (" (truck)" if structure["status"] == "truck" else "")
            entry = kinds.setdefault(label, [len(kinds) + 1, 0, colour_for(structure, label)])
            entry[1] += 1
            pixel = project_top_down(shot, image.width, image.height, structure["at"])
            if pixel is None or not (0 <= pixel[0] < image.width and 0 <= pixel[1] < image.height):
                off_image += 1
                continue
            draw_numbered(draw, font, pixel, entry[0], entry[2])
    lines = ["{:>2}  {} x{}".format(number, label, count) for label, (number, count, _) in kinds.items()]
    if off_image:
        lines.append("{} outside the picture".format(off_image))
    line_height = scaled(34, image)
    width = max([draw.textbbox((0, 0), line, font=legend_font)[2] for line in lines] + [0]) + 20
    top = scaled(52, image)
    draw.rectangle([0, top, width, top + 8 + line_height * len(lines)], fill=(0, 0, 0))
    colours = [colour for _, _, colour in kinds.values()] + [(255, 255, 255)]
    for index, line in enumerate(lines):
        draw.text((10, top + 4 + index * line_height), line, font=legend_font, fill=colours[index])
    draw.rectangle([0, 0, image.width, scaled(46, image)], fill=(0, 0, 0))
    draw.text((10, 5), title, font=load_font(scaled(32, image)), fill=(255, 255, 255))
    out_path = path.replace(".png", "_labels.png")
    image.save(out_path)
    return out_path


def tile(paths, tile_width, columns, captions):
    images = [Image.open(path).convert("RGB") for path in paths]
    tile_height = int(tile_width * images[0].height / images[0].width)
    rows = (len(images) + columns - 1) // columns
    caption_height = 28
    sheet = Image.new("RGB", (columns * tile_width, rows * (tile_height + caption_height)), (20, 20, 20))
    draw = ImageDraw.Draw(sheet)
    font = load_font(18)
    for index, (image, caption) in enumerate(zip(images, captions)):
        column, row = index % columns, index // columns
        x, y = column * tile_width, row * (tile_height + caption_height)
        sheet.paste(image.resize((tile_width, tile_height), Image.LANCZOS), (x, y + caption_height))
        draw.text((x + 8, y + 4), caption, font=font, fill=(255, 255, 255))
    return sheet


def find_missing(folder, checkpoints):
    return [shot["file"] for checkpoint in checkpoints for shot in checkpoint["shots"]
            if not os.path.exists(os.path.join(folder, shot["file"]))]


def main():
    folder = sys.argv[1]
    checkpoints = [json.load(open(path)) for path in sorted(glob.glob(os.path.join(folder, "*_t*.json")))]
    missing = find_missing(folder, checkpoints)
    if missing or not checkpoints:
        print("missing pictures:", missing or "no checkpoint JSON")
        sys.exit(1)
    timelines = {}
    for checkpoint in checkpoints:
        for shot in checkpoint["shots"]:
            if shot["view"] == "map":
                total = sum(len(player["structures"]) for player in checkpoint["players"])
                label_numbered(folder, checkpoint, shot, checkpoint["players"], "{}  whole map  {} AI structures  game {}s  (north up)".format(
                    checkpoint["map"], total, checkpoint["game_seconds"]))
        for player in checkpoint["players"]:
            shots = [shot for shot in checkpoint["shots"] if shot["player"] == player["player"]]
            views = []
            wall_views = [(os.path.join(folder, shot["file"]), shot["view"]) for shot in shots
                          if shot["view"].startswith("wall_") and os.path.exists(os.path.join(folder, shot["file"]))]
            if wall_views:
                sheet = tile([path for path, _ in wall_views], SHEET_TILE_WIDTH, 3,
                             ["{} game {}s: {}".format(checkpoint["map"], checkpoint["game_seconds"], caption)
                              for _, caption in wall_views])
                sheet.save(os.path.join(folder, "sheet_walls_{}_P{}.png".format(checkpoint["checkpoint"], player["player"])))
            shots = [shot for shot in shots if not shot["view"].startswith("wall_")]
            for shot in shots:
                if shot["view"] == "top_wide":
                    labelled = label_numbered(folder, checkpoint, shot, [player], "{}  P{}  {} structures  game {}s  (north up)".format(
                        checkpoint["map"], player["player"], len(player["structures"]), checkpoint["game_seconds"]))
                    views.append((labelled, shot["view"] + " (north up)"))
                elif shot["view"] == "top":
                    labelled = label_top_down(folder, checkpoint, shot, player)
                    views.append((labelled or os.path.join(folder, shot["file"]), shot["view"] + " (north up)"))
                    if labelled and shot["view"] == "top":
                        timelines.setdefault(player["player"], []).append((labelled, checkpoint["game_seconds"]))
                else:
                    views.append((os.path.join(folder, shot["file"]), shot["view"]))
            views = [(path, caption) for path, caption in views if os.path.exists(path)]
            if views:
                sheet = tile([path for path, _ in views], SHEET_TILE_WIDTH, 3,
                             ["{} game {}s: {}".format(checkpoint["map"], checkpoint["game_seconds"], caption)
                              for _, caption in views])
                sheet.save(os.path.join(folder, "sheet_{}_P{}.png".format(checkpoint["checkpoint"], player["player"])))
    for player, entries in timelines.items():
        sheet = tile([path for path, _ in entries], TIMELINE_TILE_WIDTH, min(len(entries), 2),
                     ["game {}s".format(seconds) for _, seconds in entries])
        sheet.save(os.path.join(folder, "timeline_P{}.png".format(player)))
    print("annotated", len(checkpoints), "checkpoints in", folder)


if __name__ == "__main__":
    main()
