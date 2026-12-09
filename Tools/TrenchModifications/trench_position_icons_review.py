"""Builds the review sheet of the trench position pictures from the finished PNGs
(trench_position_icons_finish.py):
  1. the five option pictures at 256 px;
  2. the same at menu tile size on a dark panel, beside two gun pit pictures and the wire and hedgehog icons, and
     pasted into a capture of the Barriers tab;
  3. the five operator icons on the backing the game draws behind them, at 48 px and at the 32 px the game uses.
Small sizes are scaled bilinear, as the game does; a sharper filter would flatter them.

  python trench_position_icons_review.py [out png]
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    'D:/UE5Projects/RTS_Survival/Saved/TrenchPositionIcons/TrenchPositionIcons_Review_v2.png')
ICONS = Path('D:/UE_Assets/Icons/TrainingUI')
ACTION_ICONS = Path('D:/UE_Assets/Icons/ActionUI/NewIcons/FieldConstruction')
MENU_CAPTURE = Path('D:/UE5Projects/RTS_Survival/Saved/TrenchPositionTests/RefinedCaptures/'
                    'TrenchPosition_Menu_BarriersTabAndGhost.png')
ROBOTO = 'D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Content/Slate/Fonts/Roboto-Regular.ttf'
ROBOTO_BOLD = 'D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Content/Slate/Fonts/Roboto-Bold.ttf'
OPTIONS = [('Trench MG 42', ICONS / 'Expansions/Ger/T_Ger_Bxp_TrenchMG42.png'),
           ('Trench Panzerschreck', ICONS / 'Expansions/Ger/T_Ger_Bxp_TrenchPanzerschreck.png'),
           ('Trench Mortar', ICONS / 'Expansions/Ger/T_Ger_Bxp_TrenchMortar.png'),
           ('Observation Post', ICONS / 'Expansions/Ger/T_Ger_Bxp_TrenchObservation.png'),
           ('Trench DShK (Soviet AI, no menu row)', ICONS / 'Expansions/Rus/T_Rus_Bxp_TrenchDShK.png')]
NEIGHBOURS = [('pit MG', ICONS / 'Expansions/Ger/T_Ger_Bxp_PitTwinMG42.png'),
              ('pit mortar', ICONS / 'Expansions/Ger/T_Ger_Bxp_PitMortar.png'),
              ('wire', ACTION_ICONS / 'T_AB_FieldConstruct_GerBarbWire.png'),
              ('hedgehog', ACTION_ICONS / 'T_AB_FieldConstruct_GerHedgehog.png')]
OPERATORS = ['MG42', 'Panzerschreck', 'Mortar', 'Observation', 'DShK']
# Tile size in the Barriers tab: 37 px in the 888 px wide capture of a 1600 px window.
TILE_SIZES = [(53, '1280 x 720'), (66, '1600 x 900'), (80, '1920 x 1080')]
# The capture's Barriers tab and the top left corner of its four position tiles.
MENU_BOX = (745, 190, 888, 345)
MENU_CELLS = [(755, 262), (799, 262), (843, 262), (755, 304)]
MENU_CELL_SIZE = (37, 36)
MENU_ZOOM = 3
# FLinearColor(0.025, 0.045, 0.03) behind the operator icon (SquadMovePreviewStances.cpp), as sRGB.
OPERATOR_BACKING = (44, 60, 48)
OPERATOR_SIZES = [48, 32]
SHEET_COLOUR = (22, 24, 22)
PANEL_COLOUR = (30, 32, 36)
TEXT_COLOUR = (226, 224, 214)
DIM_TEXT_COLOUR = (150, 150, 142)
MARGIN = 16
GAP = 10


def font(size, bold=False):
    return ImageFont.truetype(ROBOTO_BOLD if bold else ROBOTO, size)


def picture(path):
    return Image.open(path).convert('RGB')


def menu_with_new_pictures():
    menu = Image.open(MENU_CAPTURE).convert('RGB')
    for (_, path), corner in zip(OPTIONS, MENU_CELLS):
        menu.paste(picture(path).resize(MENU_CELL_SIZE, Image.BILINEAR), corner)
    tab = menu.crop(MENU_BOX)
    return tab.resize((tab.width * MENU_ZOOM, tab.height * MENU_ZOOM), Image.NEAREST)


def main():
    menu = menu_with_new_pictures()
    width = MARGIN * 2 + 5 * 256 + 4 * GAP
    tiles_height = sum(size + 44 for size, _ in TILE_SIZES)
    middle_height = max(menu.height, tiles_height) + 30
    operator_height = 30 + 100 + 26
    height = MARGIN + 30 + 256 + 26 + 24 + 30 + middle_height + 24 + operator_height + MARGIN
    sheet = Image.new('RGB', (width, height), SHEET_COLOUR)
    draw = ImageDraw.Draw(sheet)

    y = MARGIN
    draw.text((MARGIN, y), 'Option pictures, 256 px', fill=TEXT_COLOUR, font=font(18, True))
    y += 30
    for index, (name, path) in enumerate(OPTIONS):
        x = MARGIN + index * (256 + GAP)
        sheet.paste(picture(path), (x, y))
        draw.text((x, y + 256 + 5), name, fill=DIM_TEXT_COLOUR, font=font(13))
    y += 256 + 26 + 24

    draw.text((MARGIN, y), 'Menu tile size (bilinear)', fill=TEXT_COLOUR, font=font(18, True))
    y += 30
    sheet.paste(menu, (MARGIN, y))
    draw.text((MARGIN, y + menu.height + 4), 'Barriers tab capture with the new pictures, x{}'.format(MENU_ZOOM),
              fill=DIM_TEXT_COLOUR, font=font(13))
    panel_left = MARGIN + menu.width + 24
    panel = (panel_left, y, width - MARGIN, y + tiles_height + 14)
    draw.rectangle(panel, fill=PANEL_COLOUR)
    row_y = y + 8
    for size, window in TILE_SIZES:
        draw.text((panel_left + 10, row_y), '{} px: the tile in a {} window'.format(size, window),
                  fill=DIM_TEXT_COLOUR, font=font(12))
        row_y += 18
        x = panel_left + 10
        for name, path in NEIGHBOURS + OPTIONS:
            sheet.paste(picture(path).resize((size, size), Image.BILINEAR), (x, row_y))
            if size == TILE_SIZES[-1][0]:
                draw.text((x, row_y + size + 3), name.split(' (')[0].replace('Trench ', ''), fill=DIM_TEXT_COLOUR,
                          font=font(10))
            x += TILE_SIZES[-1][0] + 6
        row_y += size + 12
    y += middle_height + 24

    draw.text((MARGIN, y), 'Operator icons on the in-game backing, 48 px and 32 px', fill=TEXT_COLOUR,
              font=font(18, True))
    y += 30
    x = MARGIN
    for name in OPERATORS:
        icon = Image.open(ICONS / 'TrenchOperator' / 'T_TrenchOperator_{}.png'.format(name)).convert('RGBA')
        label_x = x
        for size in OPERATOR_SIZES:
            box = Image.new('RGBA', (size + 4, size + 4), OPERATOR_BACKING + (255,))
            box.alpha_composite(icon.resize((size, size), Image.BILINEAR), (2, 2))
            sheet.paste(box.convert('RGB'), (x, y))
            x += size + 4 + 8
        # The same at 3x, to see what was rendered.
        large = Image.new('RGBA', (100, 100), OPERATOR_BACKING + (255,))
        large.alpha_composite(icon.resize((96, 96), Image.LANCZOS), (2, 2))
        sheet.paste(large.convert('RGB'), (x, y))
        x += 100 + 30
        draw.text((label_x, y + 100 + 5), 'T_TrenchOperator_' + name, fill=DIM_TEXT_COLOUR, font=font(12))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(OUT)
    print('review sheet', OUT)


main()
