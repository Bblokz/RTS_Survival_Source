"""Minimap icon of EMinimapIconType::Convoy (2026-12-06): the lead truck of every enemy convoy (AConvoy) shows one
upright red roundel with a cream cargo truck (side view, facing right). Same look as the Train roundel
(Tools/BerlinMap/mission/rail_assault_icon/make_train_minimap_icon.py): red ring on dark red, cream symbol, dark outline,
soft shadow.

Run:  python make_convoy_minimap_icon.py      then ue_apply_convoy_minimap_icon.py in a headless editor.
Writes Final/T_MinimapIcon_Convoy.png (64 px texture), a 256 px master and a proof sheet at the real draw size.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TRAIN_DIR = os.path.join(HERE, "..", "BerlinMap", "mission", "rail_assault_icon")
sys.path.insert(0, os.path.normpath(TRAIN_DIR))

from PIL import Image  # noqa: E402

import make_train_minimap_icon as roundel  # noqa: E402

OUT = os.path.join(HERE, "Final")
DRAW_SIZE = 30          # M_SizeXY in DA_MinimapIcon (Slate pixels)


def convoy_icon(ring=roundel.RING, plate=roundel.PLATE):
    """Upright roundel; the truck faces right (side view), so the icon must not turn with the minimap."""
    art = roundel.Art()
    cream = roundel.CREAM
    art.disc(32, 32, 26.5, ring)
    art.disc(32, 32, 22.5, plate)
    # Canvas-covered cargo bed at the rear (left) with two hoop ribs showing through.
    art.rect(12.0, 20.0, 34.5, 37.0, cream, radius=3.2)
    art.rect(19.2, 22.0, 20.6, 35.0, plate)
    art.rect(26.2, 22.0, 27.6, 35.0, plate)
    # Cab with its window, then the bonnet sloping down to the front bumper.
    art.rect(35.5, 21.5, 44.0, 37.0, cream, radius=1.2)
    art.rect(37.4, 23.6, 42.4, 28.6, plate, radius=0.6)
    art.poly([(43.5, 27.5), (50.5, 30.0), (52.0, 37.0), (43.5, 37.0)], cream)
    # Chassis rail under bed and cab.
    art.rect(11.5, 36.0, 52.5, 39.0, cream)
    # Wheels: twin rear axle, one front axle, dark hubs.
    for wheel_x in (17.5, 26.5, 45.5):
        art.disc(wheel_x, 41.5, 4.6, cream)
        art.disc(wheel_x, 41.5, 1.6, plate)
    return art.finish()


def proof(texture):
    src = os.path.join(roundel.PROJECT, "Saved", "AgentNotes", "wave_ui_review", "marker_minimap_zoom.png")
    if os.path.isfile(src):
        patch = Image.open(src).convert("RGBA").crop((100, 190, 260, 270))
    else:
        patch = Image.new("RGBA", (160, 80), (58, 62, 48, 255))
    train = os.path.join(TRAIN_DIR, "Final", "T_MinimapIcon_Train.png")
    if os.path.isfile(train):
        roundel.gpu_draw(patch, Image.open(train).convert("RGBA"), 40.3, 40.6, 32)
    roundel.gpu_draw(patch, texture, 110.4, 40.3, DRAW_SIZE)
    sheet = Image.new("RGBA", (patch.width * 6, patch.height * 7 + 10), (26, 27, 30, 255))
    sheet.paste(patch, (0, 0))
    sheet.paste(patch.resize((patch.width * 6, patch.height * 6), Image.NEAREST), (0, patch.height + 10))
    sheet.save(os.path.join(OUT, "proof_convoy_icon.png"))


def write_bonus_icon():
    # MissionObjectivePlateSettings.cpp BonusLabelHex (sRGB), with a dark green field for contrast.
    art = convoy_icon(ring=tuple(bytes.fromhex("86CF9A")), plate=(19, 70, 42))
    texture = roundel.clean_transparent(art.resize((roundel.TEX, roundel.TEX), Image.LANCZOS))
    texture.save(os.path.join(OUT, "T_MinimapIcon_ConvoyBonus.png"))


def main():
    os.makedirs(OUT, exist_ok=True)
    big = convoy_icon()
    texture = roundel.clean_transparent(big.resize((roundel.TEX, roundel.TEX), Image.LANCZOS))
    texture.save(os.path.join(OUT, "T_MinimapIcon_Convoy.png"))
    roundel.clean_transparent(big.resize((roundel.MASTER, roundel.MASTER), Image.LANCZOS)).save(
        os.path.join(OUT, "T_MinimapIcon_Convoy_Master256.png"))
    proof(texture)
    write_bonus_icon()
    print("written", OUT)


if __name__ == "__main__":
    main()
