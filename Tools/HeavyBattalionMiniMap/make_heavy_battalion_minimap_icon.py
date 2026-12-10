"""Minimap icon of EMinimapIconType::HeavyTankBattalion (2026-12-09): the Soviet heavy tank battalion (KV-1, T-28, KV-2,
IS-1, KV-3; AEnemyBattalionMuster, Berlin) that attacks the player's base shows one upright red hexagon with a KV-1
side view (facing right). Same family as the Train and Convoy roundels (red ring on dark red, cream symbol, dark
outline, soft shadow), but the frame is the command-card hexagon instead of a disc.

Hexagon: the shape baked into the 180 px command-card icons (T_AimAbility_*, T_AB_*, T_Beh_*; measured on
Saved/ActionIconDesigns/current_T_AimAbility_APBarrage.png and the old T_Beh_* refs): points left and right, flat top and
bottom, 180 wide x 158 high (half-height / half-width = 79 / 90), top edge from x 45 to 135. Same numbers as
Tools/BarrageIcons/pbr_beh_compose.py hex_dist (H=79, W=90).

Tank: proportions checked against an orthographic side render of the project's KV-1 (render_kv1_side_mask.py, the
Reference/ folder), then exaggerated for 30 px: a big slab turret, the short thick L-11 gun barely past the hull nose,
a fender gap and a wide track with five road-wheel hubs.

Run:  python make_heavy_battalion_minimap_icon.py      then ue_apply_heavy_battalion_minimap_icon.py in a headless editor.
Writes per variant Final/T_MinimapIcon_HeavyTankBattalion_<V>.png (64 px texture) and _<V>_Master256.png, the pick
Final/T_MinimapIcon_HeavyTankBattalion.png (+ _Master256) and the review sheet Final/proof_heavy_battalion_icon.png.
"""
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.normpath(os.path.join(HERE, ".."))
TRAIN_DIR = os.path.join(TOOLS, "BerlinMap", "mission", "rail_assault_icon")
CONVOY_DIR = os.path.join(TOOLS, "ConvoyMiniMap")
sys.path.insert(0, TRAIN_DIR)

from PIL import Image, ImageDraw, ImageEnhance, ImageFont  # noqa: E402

import make_train_minimap_icon as roundel  # noqa: E402

OUT = os.path.join(HERE, "Final")
NAME = "T_MinimapIcon_HeavyTankBattalion"
# M_SizeXY in DA_MinimapIcon (Slate pixels). AEnemyBattalionMuster draws this as the BADGE over the IncomingWave
# heading chevron (32 px): at 24 the hex is about as big as the wave skull badge and the chevron shows (chevron_strip).
# If the battalion's HeadingIcon is set to None (one badge, like the Berlin rail assault Train), use 32: at the same
# size the hex is 12 % shorter than a roundel (79/90), so 32 matches the 30 px Convoy roundel.
DRAW_SIZE = 24
PICK = "A"

# Command-card hexagon: half-height / half-width = 79 / 90; the top edge is half as long as the full width.
HEX_RATIO = 79.0 / 90.0
HEX_HALF_WIDTH = 27.0   # outer rim on the 64 grid (roundels use r 26.5)
HEX_RIM = 4.0           # rim thickness on the flat top/bottom (roundels: 26.5 - 22.5)

DARK = (34, 27, 25)     # variant B plate: gunmetal-brown, close to the HUD panels


def hexagon(half_width, cx=32.0, cy=32.0):
    half_height = half_width * HEX_RATIO
    return [(cx - half_width, cy), (cx - half_width / 2, cy - half_height), (cx + half_width / 2, cy - half_height),
            (cx + half_width, cy), (cx + half_width / 2, cy + half_height), (cx - half_width / 2, cy + half_height)]


def inner_half_width():
    """Inset the hex by HEX_RIM on every edge (flat edges and slanted edges get the same perpendicular rim)."""
    return HEX_HALF_WIDTH - HEX_RIM / HEX_RATIO


def draw_kv1(art, body, holes):
    """KV-1 side view facing right, centred on (32, 32). body = silhouette colour, holes = the plate behind it."""
    # Track: one long rounded band; sprocket (rear, left) and idler (front, right) give the rounded ends.
    art.rect(14.5, 35.6, 49.5, 45.0, body, radius=4.6)
    # Five road-wheel hubs along the lower run (the KV-1 has six; five read better at 30 px).
    for wheel_x in (19.6, 25.6, 31.6, 37.6, 43.6):
        art.disc(wheel_x, 41.0, 1.55, holes)
    # Fender gap between the track and the hull sides (the KV-1 hull overhangs the track).
    art.rect(15.5, 34.4, 48.5, 35.8, holes)
    # Hull: upper hull box, sloped rear plate (left) and sloped glacis to the nose (right).
    art.poly([(14.0, 34.4), (15.5, 28.6), (45.0, 28.6), (50.0, 32.0), (50.0, 34.4)], body)
    # Turret: big slab with sloped front and rear faces; its ring sits a little forward of the hull middle.
    art.poly([(22.5, 28.8), (23.8, 19.4), (38.8, 19.4), (40.4, 28.8)], body)
    # Commander's periscope / hatch bump on the roof.
    art.rect(27.0, 17.6, 31.0, 19.8, body, radius=0.6)
    # L-11: boxy mantlet, thick recoil sleeve, short barrel; the muzzle stops inside the plate (x 49.6 at this height).
    art.rect(39.6, 20.6, 42.8, 27.4, body, radius=0.6)
    art.rect(42.2, 21.4, 46.0, 25.6, body)
    art.rect(45.6, 22.0, 49.6, 25.0, body)


def variant_art(key):
    """A: red hex, cream tank (Convoy family). B: dark hex, red rim, cream tank. C: red hex, cream rim, dark tank."""
    art = roundel.Art()
    outer = hexagon(HEX_HALF_WIDTH)
    inner = hexagon(inner_half_width())
    if key == "A":
        art.poly(outer, roundel.RING)
        art.poly(inner, roundel.PLATE)
        draw_kv1(art, roundel.CREAM, roundel.PLATE)
    elif key == "B":
        art.poly(outer, roundel.RING)
        art.poly(inner, DARK)
        draw_kv1(art, roundel.CREAM, DARK)
    elif key == "C":
        art.poly(outer, roundel.CREAM)
        art.poly(inner, roundel.RING)
        draw_kv1(art, roundel.OUTLINE, roundel.RING)
    else:
        raise ValueError(key)
    return art.finish()


def to_texture(big, size):
    return roundel.clean_transparent(big.resize((size, size), Image.LANCZOS))


def berlin_patch(width, height):
    """Berlin ruins seen from above (Reichstag base top shot), toned down to the minimap's dark grey."""
    src = os.path.join(roundel.PROJECT, "Saved", "BerlinReichstagBase", "shots", "overview_top.png")
    if not os.path.isfile(src):
        return Image.new("RGBA", (width, height), (70, 70, 66, 255))
    shot = Image.open(src).convert("RGB").crop((1260, 60, 1739, 540))
    shot = ImageEnhance.Color(shot).enhance(0.35)
    shot = ImageEnhance.Brightness(shot).enhance(0.55)
    return shot.resize((width, height), Image.LANCZOS).convert("RGBA")


def minimap_patch(width, height):
    """A real in-game minimap crop (rail assault test, Intro map), screenshot taken at 2x, so halved to true size."""
    src = os.path.join(roundel.PROJECT, "Saved", "RailAssaultIcon", "shot_train_group_minimap.png")
    if not os.path.isfile(src):
        return Image.new("RGBA", (width, height), (58, 62, 48, 255))
    shot = Image.open(src).convert("RGB").crop((150, 140, 150 + width * 2, 140 + height * 2))
    return shot.resize((width, height), Image.LANCZOS).convert("RGBA")


def reference_icons():
    icons = []
    for path, size in ((os.path.join(TRAIN_DIR, "Final", "T_MinimapIcon_Train.png"), 32),
                       (os.path.join(CONVOY_DIR, "Final", "T_MinimapIcon_Convoy.png"), 30)):
        if os.path.isfile(path):
            icons.append((Image.open(path).convert("RGBA"), size))
    return icons


def proof_strip(background, textures):
    """One strip: Train 32 + Convoy 30, then every variant at 30 and 24 px, then the pick at DRAW_SIZE, true size."""
    patch = background(300, 48)
    x = 22.0
    for texture, size in reference_icons():
        roundel.gpu_draw(patch, texture, x, 24.0, size)
        x += 36.0
    x += 8.0
    for key in sorted(textures):
        roundel.gpu_draw(patch, textures[key], x, 24.0, 30)
        roundel.gpu_draw(patch, textures[key], x + 28.0, 26.0, 24)
        x += 58.0
    roundel.gpu_draw(patch, textures[PICK], x + 2.0, 24.0, DRAW_SIZE)
    return patch


def chevron_strip(textures):
    """The battalion marker draws the IncomingWave chevron (heading, 32 px) under this badge at the group's centre
    (AEnemyBattalionMuster: HeadingIcon IncomingWave, BadgeIcon HeavyTankBattalion). Wave chevron + skull badge first,
    then the pick at 32 / 26 / 24 px over the chevron, each pointing right and up-left."""
    patch = minimap_patch(300, 48)
    wave = os.path.join(roundel.PROJECT, "Saved", "AgentNotes", "wave_ui_review", "icon_src")
    chevron_path = os.path.join(wave, "T_MinimapIcon_IncomingWave.png")
    if not os.path.isfile(chevron_path):
        return patch
    chevron = Image.open(chevron_path).convert("RGBA")
    skull = Image.open(os.path.join(wave, "T_MinimapIcon_IncomingWaveBadge.png")).convert("RGBA")
    x = 22.0
    for angle in (0, 135):
        roundel.gpu_draw(patch, chevron.rotate(angle, Image.BILINEAR), x, 24.0, 32)
        roundel.gpu_draw(patch, skull, x, 24.0, 32)
        x += 32.0
    x += 6.0
    for size in (32, 26, 24):
        for angle in (0, 135):
            roundel.gpu_draw(patch, chevron.rotate(angle, Image.BILINEAR), x, 24.0, 32)
            roundel.gpu_draw(patch, textures[PICK], x, 24.0, size)
            x += 32.0
        x += 4.0
    return patch


def label(sheet, xy, text):
    ImageDraw.Draw(sheet).text(xy, text, fill=(225, 220, 205, 255), font=ImageFont.load_default())


def proof(masters, textures):
    zoom = 4
    strips = [proof_strip(berlin_patch, textures), proof_strip(minimap_patch, textures), chevron_strip(textures)]
    titles = ["Berlin ruins (Reichstag top shot, toned to minimap): Train 32, Convoy 30 | A 30, A 24 | B 30, B 24 |"
              " C 30, C 24 | pick %s at %d" % (PICK, DRAW_SIZE),
              "Real minimap crop: same order",
              "Over the IncomingWave chevron (32 px, heading right / up-left): wave skull badge | pick %s at 32 | 26 | 24"
              % PICK]
    width = strips[0].width * zoom
    big_h = 200
    sheet = Image.new("RGBA", (width, 30 + big_h + 20 + (strips[0].height * (zoom + 1) + 30) * len(strips)),
                      (26, 27, 30, 255))
    label(sheet, (10, 8), "Heavy tank battalion minimap icon: variants at 256 px master, then true size (30 px and 24 px)"
          " beside Train 32 / Convoy 30, then 4x NEAREST.")
    x = 10
    for key in sorted(masters):
        sheet.alpha_composite(masters[key].resize((big_h, big_h), Image.LANCZOS), (x, 30))
        label(sheet, (x + 6, 30 + big_h), "Variant " + key + (" (pick)" if key == PICK else ""))
        x += big_h + 30
    y = 30 + big_h + 20
    for strip, title in zip(strips, titles):
        label(sheet, (10, y), title)
        y += 16
        sheet.alpha_composite(strip, (10, y))
        y += strip.height + 6
        sheet.alpha_composite(strip.resize((strip.width * zoom, strip.height * zoom), Image.NEAREST), (0, y))
        y += strip.height * zoom + 8
    sheet.save(os.path.join(OUT, "proof_heavy_battalion_icon.png"))


def main():
    os.makedirs(OUT, exist_ok=True)
    masters, textures = {}, {}
    for key in "ABC":
        big = variant_art(key)
        textures[key] = to_texture(big, roundel.TEX)
        masters[key] = to_texture(big, roundel.MASTER)
        textures[key].save(os.path.join(OUT, "%s_%s.png" % (NAME, key)))
        masters[key].save(os.path.join(OUT, "%s_%s_Master256.png" % (NAME, key)))
        alpha = textures[key].getchannel("A")
        border = max(max(alpha.crop((0, 0, 64, 1)).getdata()), max(alpha.crop((0, 63, 64, 64)).getdata()),
                     max(alpha.crop((0, 0, 1, 64)).getdata()), max(alpha.crop((63, 0, 64, 64)).getdata()))
        print("variant", key, "border alpha", border)
    textures[PICK].save(os.path.join(OUT, NAME + ".png"))
    masters[PICK].save(os.path.join(OUT, NAME + "_Master256.png"))
    proof(masters, textures)
    print("written", OUT, "pick", PICK)


if __name__ == "__main__":
    main()
