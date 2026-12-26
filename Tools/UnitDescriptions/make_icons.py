"""Draws the panel's own icons: the white stat pictograms and the effect badges, as PNG files for fill_unit_descriptions.py.
Usage: python make_icons.py     (needs Pillow; output: D:/UE_Assets/Icons/UnitDescription)

The badges come from Saved/UnitDescriptionDesigns/icons/badges (the approved sketches); without that folder the copies in the
output folder stay as they are.
"""
import os

from PIL import Image, ImageDraw

OUT = "D:/UE_Assets/Icons/UnitDescription"
BADGES = "D:/UE5Projects/RTS_Survival/Saved/UnitDescriptionDesigns/icons/badges"
SIZE, OVERSAMPLE = 64, 8
# Straight lines only, in a 24 x 24 box.
PICTOGRAMS = {
    "T_UD_Health": [[(9, 2), (15, 2), (15, 9), (22, 9), (22, 15), (15, 15), (15, 22), (9, 22), (9, 15), (2, 15), (2, 9), (9, 9)]],
    "T_UD_Armor": [[(12, 1), (21, 4), (21, 11), (20.3, 14.6), (18.6, 18), (16, 20.8), (12, 23), (8, 20.8), (5.4, 18), (3.7, 14.6),
                    (3, 11), (3, 4)]],
    "T_UD_Speed": [[(2, 4), (7, 4), (13, 12), (7, 20), (2, 20), (8, 12)], [(11, 4), (16, 4), (22, 12), (16, 20), (11, 20), (17, 12)]],
    "T_UD_FireRate": [[(2, 6), (13, 6), (16, 8), (13, 10), (2, 10)], [(2, 14), (13, 14), (16, 16), (13, 18), (2, 18)],
                      [(18, 7), (22, 7), (22, 9), (18, 9)], [(18, 15), (22, 15), (22, 17), (18, 17)]],
}
BADGE_NAMES = {
    "stop_light": "StopLight", "stop_medium": "StopMedium", "stop_inf": "StopInfantry", "cover": "Cover",
    "crush_heavy": "CrushHeavy", "crush_light": "CrushVehicle", "slots": "ExpansionSlots", "crew": "Crew", "blast": "Blast",
    "cross": "Cross",
}

os.makedirs(OUT, exist_ok=True)
for name, shapes in PICTOGRAMS.items():
    big = Image.new("L", (SIZE * OVERSAMPLE, SIZE * OVERSAMPLE), 0)
    draw = ImageDraw.Draw(big)
    for shape in shapes:
        draw.polygon([(x / 24 * big.width, y / 24 * big.height) for x, y in shape], fill=255)
    icon = Image.new("RGBA", (SIZE, SIZE), (255, 255, 255, 0))
    icon.putalpha(big.resize((SIZE, SIZE), Image.LANCZOS))
    icon.save("%s/%s.png" % (OUT, name))
for source, name in BADGE_NAMES.items():
    path = "%s/%s.png" % (BADGES, source)
    if os.path.exists(path):
        badge = Image.open(path).convert("RGBA")
        badge.resize((128, 128), Image.LANCZOS).save("%s/T_UD_%s.png" % (OUT, name))
print("icons in", OUT, len(os.listdir(OUT)))
