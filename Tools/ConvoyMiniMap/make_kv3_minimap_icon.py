"""Draw the ridge KV-3 in the same roundel and palette as the convoy truck."""
from pathlib import Path
from make_convoy_minimap_icon import roundel, Image


def draw():
    art = roundel.Art()
    cream, field = roundel.CREAM, roundel.PLATE
    art.disc(32, 32, 26.5, roundel.RING)
    art.disc(32, 32, 22.5, field)
    # Tall tapered turret, cupola, mantlet and long 107 mm barrel.
    art.rect(23, 18, 30, 22, cream, radius=1)
    art.poly([(17, 26), (21, 21), (33, 21), (38, 25), (38, 30), (18, 30)], cream)
    art.rect(37, 24, 41, 29, cream)
    art.rect(40, 25, 54, 27.8, cream)
    # Extended KV chassis, sloped glacis and seven road wheels.
    art.poly([(12, 31.5), (40, 31.5), (49, 36), (49, 39), (12, 39)], cream)
    art.poly([(12, 38), (49, 38), (43, 45), (18, 45)], cream)
    for wheel in range(7):
        art.disc(18.5 + 4 * wheel, 40.7, 1.65, field)
    return roundel.clean_transparent(art.finish().resize((roundel.TEX, roundel.TEX), Image.LANCZOS))


if __name__ == '__main__':
    draw().save(Path(__file__).parent / 'Final' / 'T_MinimapIcon_KV3.png')
