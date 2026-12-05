"""Builds Saved/FieldKits/RoofGrenade/RoofGrenade_Captures.png from the test's captures (run_field_kit_roof_grenade_test.sh capture).

Usage: python make_roof_grenade_contact_sheet.py
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[3] / "Saved" / "FieldKits" / "RoofGrenade"
CAPTURE = ROOT / "Capture"
HOSTS = ["Puma", "Puma_DualBarrel", "Puma_OverchargedBeam", "Puma_RadixiteSniper", "FlamePuma", "Sdkfz234_3",
         "Sdkfz234_3_IncendiarySupport", "Sdkfz234_3_StummelAssault", "Puma_BuiltAfterResearch", "Control_Sdkfz231"]
VIEWS = ["RearQuarter", "Side", "Top", "Engaged_Wide"]
CELL_WIDTH = 480
LABEL_WIDTH = 230
HEADER_HEIGHT = 34


def main():
    first = Image.open(CAPTURE / f"{HOSTS[0]}_{VIEWS[0]}.png")
    cell_height = round(first.height * CELL_WIDTH / first.width)
    sheet = Image.new("RGB", (LABEL_WIDTH + CELL_WIDTH * len(VIEWS), HEADER_HEIGHT + cell_height * len(HOSTS)),
                      (24, 24, 24))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.truetype("arial.ttf", 20)
    for column, view in enumerate(VIEWS):
        draw.text((LABEL_WIDTH + column * CELL_WIDTH + 10, 6), view, fill=(230, 230, 230), font=font)
    for row, host in enumerate(HOSTS):
        top = HEADER_HEIGHT + row * cell_height
        draw.text((10, top + cell_height // 2 - 10), host.replace("_", " "), fill=(230, 230, 230), font=font)
        for column, view in enumerate(VIEWS):
            path = CAPTURE / f"{host}_{view}.png"
            if not path.exists():
                continue
            cell = Image.open(path).convert("RGB").resize((CELL_WIDTH, cell_height), Image.LANCZOS)
            sheet.paste(cell, (LABEL_WIDTH + column * CELL_WIDTH, top))
    output = ROOT / "RoofGrenade_Captures.png"
    sheet.save(output)
    print(output)


if __name__ == "__main__":
    main()
