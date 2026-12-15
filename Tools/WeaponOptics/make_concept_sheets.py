"""Lays the Zeiss optics concept renders out as one sheet per concept (hero, side and game-distance views).

python make_concept_sheets.py <concepts dir>
"""
import sys

from PIL import Image, ImageDraw, ImageFont

GUNS = [('SM_Ger_InfWeapon_FG42', 'FG 42'), ('SM_Weapon_MP44', 'StG 44')]
CONCEPTS = {
    'A': ('Concept A - Zeiss Zielvier, high claw mount (4x)',
          'ZF 4 style scope, 30 cm, 48 mm objective bell, two lever rings on a raised base. Closest to the real thing.'),
    'B': ('Concept B - Zeiss Zielsechs long tube (6x)',
          '42 cm scope, 50 mm objective with sun hood and brass band, rubber eyecup, three big drums on a saddle mount.'),
    'C': ('Concept C - Zeiss night optic, Vampir style',
          'Feldgrau converter scope under a 13 cm infrared lamp drum with a dull red lens. The biggest silhouette.'),
}
WIDTH = 1920
BACKGROUND = (24, 25, 27)
TEXT = (226, 222, 210)
MUTED = (150, 148, 140)


def font(size, bold=False):
    name = 'C:/Windows/Fonts/segoeuib.ttf' if bold else 'C:/Windows/Fonts/segoeui.ttf'
    return ImageFont.truetype(name, size)


def fit(image, width):
    height = round(image.height * width / image.width)
    return image.resize((width, height), Image.LANCZOS)


def game_size(path):
    """The hero view shrunk until the gun is about as long as a soldier's rifle on screen in game (~70 px), then
    shown at 3x with hard pixels, so the silhouette can be judged as the player will see it."""
    small = Image.open(path).resize((140, 79), Image.LANCZOS)
    return small.resize((small.width * 3, small.height * 3), Image.NEAREST)


def sheet(concepts_dir, letter):
    title, line = CONCEPTS[letter]
    heroes = [fit(Image.open('%s/%s_%s_hero.png' % (concepts_dir, letter, gun)), WIDTH // 2) for gun, _ in GUNS]
    sides = [fit(Image.open('%s/%s_%s_side.png' % (concepts_dir, letter, gun)), WIDTH // 2) for gun, _ in GUNS]
    games = []
    for gun, label in GUNS:
        games.append(('%s default' % label, game_size('%s/0_%s_hero.png' % (concepts_dir, gun))))
        games.append(('%s with optic' % label, game_size('%s/%s_%s_hero.png' % (concepts_dir, letter, gun))))
    header = 110
    game_height = games[0][1].height + 80
    height = header + heroes[0].height + sides[0].height + game_height + 30
    canvas = Image.new('RGB', (WIDTH, height), BACKGROUND)
    draw = ImageDraw.Draw(canvas)
    draw.text((28, 16), title, fill=TEXT, font=font(40, bold=True))
    draw.text((30, 68), line, fill=MUTED, font=font(24))
    y = header
    for index, (hero, side) in enumerate(zip(heroes, sides)):
        canvas.paste(hero, (index * WIDTH // 2, y))
        canvas.paste(side, (index * WIDTH // 2, y + hero.height))
        draw.text((index * WIDTH // 2 + 20, y + 12), GUNS[index][1], fill=TEXT, font=font(34, bold=True))
    y += heroes[0].height + sides[0].height + 10
    draw.text((28, y), 'At game size (about 70 px long, shown 3x):', fill=MUTED, font=font(24))
    y += 36
    x = 28
    for label, image in games:
        canvas.paste(image, (x, y))
        draw.text((x + 8, y + image.height + 2), label, fill=MUTED, font=font(20))
        x += image.width + 12
    out = '%s/Sheet_%s.png' % (concepts_dir, letter)
    canvas.save(out)
    return out


def main():
    concepts_dir = sys.argv[1]
    for letter in CONCEPTS:
        print(sheet(concepts_dir, letter))


main()
