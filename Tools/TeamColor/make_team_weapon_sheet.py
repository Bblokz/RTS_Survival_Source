"""Team weapon team colour sheet: one row per gun, columns Default / Red / Blue / Yellow (team_weapon_team_colors.txt).

Usage: python make_team_weapon_sheet.py <out.png> <capture folder> [more capture folders...] [--view RtsCamera]
A cell is taken from the first folder that has it, so a later run can fill the guns an earlier run did not picture.
"""
import argparse
import csv
import os

from PIL import Image, ImageDraw

COLUMNS = ["Default", "Red", "Blue", "Yellow"]
UNITS = ["Pak38", "Pak40", "Flak37", "Flak88", "Lefh", "Sfh18", "Morser", "Mortar", "PzIIIM_Ref"]
CELL = 300
LABEL = 110
CROP_ZOOM = 1.0


def load_cell(folders, name, view):
    for folder in folders:
        unit_folder = os.path.join(folder, name)
        path = os.path.join(unit_folder, f"{name}_{view}_idle.png")
        if not os.path.exists(path):
            continue
        picture = Image.open(path).convert("RGB")
        box = None
        crops = os.path.join(unit_folder, "crops.csv")
        if os.path.exists(crops):
            with open(crops, newline="") as handle:
                for row in csv.reader(handle):
                    if len(row) == 5 and row[0] == f"{name}_{view}_idle.png":
                        box = tuple(float(v) for v in row[1:])
        if box:
            # crops.csv holds the unit's pixel box: left, top, right, bottom.
            cx, cy = (box[0] + box[2]) / 2, (box[1] + box[3]) / 2
            half = max(box[2] - box[0], box[3] - box[1]) / 2 * CROP_ZOOM
            picture = picture.crop((int(cx - half), int(cy - half), int(cx + half), int(cy + half)))
        return picture.resize((CELL, CELL))
    return None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("out")
    parser.add_argument("folders", nargs="+")
    parser.add_argument("--view", default="RtsCamera")
    parser.add_argument("--units", default=",".join(UNITS))
    args = parser.parse_args()
    units = [u for u in args.units.split(",") if any(
        os.path.isdir(os.path.join(f, f"{u}_{c}")) for f in args.folders for c in COLUMNS)]
    sheet = Image.new("RGB", (LABEL + CELL * len(COLUMNS), 24 + CELL * len(units)), (24, 24, 26))
    draw = ImageDraw.Draw(sheet)
    for column, colour in enumerate(COLUMNS):
        draw.text((LABEL + column * CELL + 6, 6), colour, fill=(235, 235, 235))
    for row, unit in enumerate(units):
        draw.text((6, 24 + row * CELL + CELL // 2), unit, fill=(235, 235, 235))
        for column, colour in enumerate(COLUMNS):
            cell = load_cell(args.folders, f"{unit}_{colour}", args.view)
            if cell is not None:
                sheet.paste(cell, (LABEL + column * CELL, 24 + row * CELL))
    sheet.save(args.out)
    print(args.out, units)


main()
