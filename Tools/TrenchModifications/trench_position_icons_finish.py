"""Finishes the trench position pictures from blender_trench_position_icons.py's renders.

Option pictures: the weapon is lifted off the trench (a soft dark edge round it, a little more light on it), the
corners are darkened, and the picture is scaled to 256 px. Then the placard badges of the other building expansion
pictures are engraved (fort bottom left, role bottom right) with TacticalIconBackgrounds/placard_portraits.py and
plans/trench_positions.txt.
Operator icons: the weapon alone, cropped to its outline, with a thin dark edge, 128 px with alpha.

  python trench_position_icons_finish.py [render dir]
Writes, under D:/UE_Assets/Icons/TrainingUI:
  Expansions/Ger/NoIcon/T_Ger_Bxp_Trench<Name>.png and Expansions/Ger/T_Ger_Bxp_Trench<Name>.png (four),
  Expansions/Rus/NoIcon/T_Rus_Bxp_TrenchDShK.png and Expansions/Rus/T_Rus_Bxp_TrenchDShK.png,
  TrenchOperator/T_TrenchOperator_<Name>.png (five).
ue_setup_trench_positions.py, step icons, imports them.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageEnhance, ImageFilter

HERE = Path(__file__).resolve().parent
PLACARDS = HERE.parent / 'TacticalIconBackgrounds'
sys.path.insert(0, str(PLACARDS))
import placard_portraits  # noqa: E402

RENDERS = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('D:/UE5Projects/RTS_Survival/Saved/TrenchPositionIcons/renders')
ICON_ROOT = Path('D:/UE_Assets/Icons/TrainingUI')
PLAN = PLACARDS / 'plans' / 'trench_positions.txt'
SIZE = 256
OPERATOR_SIZE = 128
# Texture name -> render name. The texture's faction prefix names its folder under Expansions.
OPTIONS = {
    'T_Ger_Bxp_TrenchMG42': 'MG42',
    'T_Ger_Bxp_TrenchPanzerschreck': 'Panzerschreck',
    'T_Ger_Bxp_TrenchMortar': 'Mortar',
    'T_Ger_Bxp_TrenchObservation': 'Observation',
    'T_Rus_Bxp_TrenchDShK': 'DShK',
}
OPERATORS = ['MG42', 'Panzerschreck', 'Mortar', 'Observation', 'DShK']

# All sizes below are in pixels of the render, as a fraction of its width.
# The dark edge round the weapon: how far it spreads and how dark it gets.
EDGE_SPREAD = 0.012
EDGE_DARKNESS = 0.5
WEAPON_BRIGHTNESS = 1.08
WEAPON_CONTRAST = 1.08
# The corners fall off to this share of their brightness.
VIGNETTE = 0.72
# The trench is warmed and saturated towards the gun pit pictures; the weapon keeps its own colours.
TRENCH_SATURATION = 1.35
TRENCH_WARMTH = (1.04, 1.0, 0.9)
SHARPEN_PERCENT = 60
# Operator icons: free border round the weapon, and its dark edge.
OPERATOR_MARGIN = 0.05
OPERATOR_EDGE = 0.012
OPERATOR_BRIGHTNESS = 1.1


def faction_folder(texture_name):
    return ICON_ROOT / 'Expansions' / texture_name.split('_')[1]


def vignette_mask(size):
    """White in the middle, falling to VIGNETTE in the corners."""
    axis = np.linspace(-1.0, 1.0, size)
    x, y = np.meshgrid(axis, axis)
    distance = np.clip((np.sqrt(x * x + y * y) - 0.55) / 0.85, 0.0, 1.0)
    shade = 1.0 - (1.0 - VIGNETTE) * distance * distance
    return Image.fromarray((shade * 255.0).astype(np.uint8))


def finish_option(render_name):
    render = Image.open(RENDERS / (render_name + '.png')).convert('RGB')
    mask = Image.open(RENDERS / (render_name + '_mask.png')).convert('RGBA').getchannel('A')
    width = render.width
    # The trench behind the weapon: darker in the corners and in a soft band round the weapon.
    shade = vignette_mask(width)
    warm_shade = [shade.point(lambda value, gain=gain: min(255, round(value * gain))) for gain in TRENCH_WARMTH]
    trench = ImageEnhance.Color(render).enhance(TRENCH_SATURATION)
    trench = ImageChops.multiply(trench, Image.merge('RGB', warm_shade))
    spread = mask.filter(ImageFilter.MaxFilter(2 * max(1, round(width * EDGE_SPREAD * 0.5)) + 1))
    edge = spread.filter(ImageFilter.GaussianBlur(width * EDGE_SPREAD))
    edge = edge.point(lambda value: round(value * EDGE_DARKNESS))
    trench = Image.composite(Image.new('RGB', render.size, (0, 0, 0)), trench, edge)
    weapon = ImageEnhance.Brightness(render).enhance(WEAPON_BRIGHTNESS)
    weapon = ImageEnhance.Contrast(weapon).enhance(WEAPON_CONTRAST)
    picture = Image.composite(weapon, trench, mask)
    picture = picture.resize((SIZE, SIZE), Image.LANCZOS)
    return picture.filter(ImageFilter.UnsharpMask(radius=1.0, percent=SHARPEN_PERCENT, threshold=2))


def finish_operator(render_name):
    render = Image.open(RENDERS / (render_name + '_operator.png')).convert('RGBA')
    box = render.getchannel('A').point(lambda value: 255 if value > 8 else 0).getbbox()
    weapon = render.crop(box)
    side = max(weapon.size)
    border = round(side * OPERATOR_MARGIN)
    canvas = Image.new('RGBA', (side + 2 * border, side + 2 * border), (0, 0, 0, 0))
    canvas.paste(weapon, (border + (side - weapon.width) // 2, border + (side - weapon.height) // 2))
    red, green, blue, alpha = canvas.split()
    colour = ImageEnhance.Brightness(Image.merge('RGB', (red, green, blue))).enhance(OPERATOR_BRIGHTNESS)
    # A thin dark edge keeps the weapon's outline on a light ground too.
    edge_size = max(1, round(canvas.width * OPERATOR_EDGE))
    edge = alpha.filter(ImageFilter.MaxFilter(2 * edge_size + 1)).filter(ImageFilter.GaussianBlur(edge_size * 0.5))
    backing = Image.new('RGBA', canvas.size, (8, 10, 8, 0))
    backing.putalpha(edge.point(lambda value: round(value * 0.85)))
    lit = colour.convert('RGBA')
    lit.putalpha(alpha)
    backing.alpha_composite(lit)
    return backing.resize((OPERATOR_SIZE, OPERATOR_SIZE), Image.LANCZOS)


def report(texture_name, picture):
    """Brightness and saturation above the badges, to compare with the gun pit pictures (about 0.32 and 0.70)."""
    pixels = np.asarray(picture.convert('RGB'), dtype=np.float32)[:170] / 255.0
    luminance = pixels @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
    highest = pixels.max(axis=2)
    saturation = np.where(highest > 0.0, (highest - pixels.min(axis=2)) / np.maximum(highest, 1e-6), 0.0)
    print('{}: brightness {:.2f}, saturation {:.2f}'.format(texture_name, luminance.mean(), saturation.mean()))


def main():
    plan = {texture: (portrait, left, right)
            for texture, portrait, left, right, _ in placard_portraits.read_plan(PLAN)}
    for texture_name, render_name in OPTIONS.items():
        folder = faction_folder(texture_name)
        portrait_path = folder / 'NoIcon' / (texture_name + '.png')
        portrait_path.parent.mkdir(parents=True, exist_ok=True)
        finish_option(render_name).save(portrait_path)
        portrait, left, right = plan[texture_name]
        if Path(portrait) != portrait_path:
            raise RuntimeError('{}: the plan reads {} but the portrait is {}'.format(PLAN.name, portrait, portrait_path))
        picture = placard_portraits.engrave(texture_name, portrait, left, right)
        picture.save(folder / (texture_name + '.png'))
        report(texture_name, picture)
    operator_folder = ICON_ROOT / 'TrenchOperator'
    operator_folder.mkdir(parents=True, exist_ok=True)
    for render_name in OPERATORS:
        target = operator_folder / 'T_TrenchOperator_{}.png'.format(render_name)
        finish_operator(render_name).save(target)
        print('operator', target)


main()
