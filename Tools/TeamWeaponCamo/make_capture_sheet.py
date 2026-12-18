"""Contact sheet of in-game Flak 88 camo captures (run_twcamo_capture.sh output): one row per draft, columns RTS
camera, front-right, RTS blue team, RTS yellow team. Each picture is cropped to the capture tool's logged box.
Usage: python make_capture_sheet.py <captures folder> <out.jpg> <row names...>  (row "Today" = the current camo)
"""
import csv
import os
import sys

from PIL import Image, ImageDraw, ImageFont

CELL = 560
LABEL = 250
COLUMNS = [("RTS camera", "Default", "RtsCamera"), ("Front-right", "Default", "FrontRight"),
           ("RTS, blue team", "Blue", "RtsCamera"), ("RTS, yellow team", "Yellow", "RtsCamera")]


def picture(folder, entry, view):
    directory = os.path.join(folder, entry)
    name = f"{entry}_{view}_idle.png"
    path = os.path.join(directory, name)
    if not os.path.exists(path):
        return None
    image = Image.open(path).convert("RGB")
    crops = os.path.join(directory, "crops.csv")
    if os.path.exists(crops):
        for row in csv.reader(open(crops)):
            if row and row[0] == name:
                x0, y0, x1, y1 = map(int, row[1:5])
                side = max(x1 - x0, y1 - y0)
                cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
                image = image.crop((cx - side // 2, cy - side // 2, cx + side // 2, cy + side // 2))
                break
    return image.resize((CELL, CELL), Image.LANCZOS)


def main(folder, out, rows):
    sheet = Image.new("RGB", (LABEL + CELL * len(COLUMNS), 44 + CELL * len(rows)), (22, 22, 24))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.truetype("arialbd.ttf", 28)
    for column, (title, _, _) in enumerate(COLUMNS):
        draw.text((LABEL + column * CELL + 12, 8), title, fill=(235, 235, 235), font=font)
    for row, name in enumerate(rows):
        y = 44 + row * CELL
        draw.text((12, y + CELL // 2 - 16), name.replace("_", " ", 1), fill=(235, 235, 235), font=font)
        for column, (_, team, view) in enumerate(COLUMNS):
            entry = name if name in ("Today", "Debug") and team == "Default" else f"{name}_{team}"
            image = picture(folder, entry, view)
            if image is not None:
                sheet.paste(image, (LABEL + column * CELL, y))
    sheet.save(out, quality=90)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
