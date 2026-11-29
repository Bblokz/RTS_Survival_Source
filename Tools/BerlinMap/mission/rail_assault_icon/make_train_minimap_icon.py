"""Minimap icon of EMinimapIconType::Train (2026-11-29): the counterattack's rail assault groups (Berlin response force)
show one upright red roundel with a cream steam locomotive at the group's centre.

Run:  python make_train_minimap_icon.py      then ue_import_train_minimap_icon.py in a commandlet.

Same look as the survival wave badge T_MinimapIcon_IncomingWaveBadge (red ring on dark red, cream symbol, dark outline,
soft shadow), but a larger roundel: it is the only icon of its group (no chevron), so it may fill the texture.
The custom-icon path draws untinted: 64x64 RGBA, no mips. Written as 64 px (texture) and 256 px (master), plus a proof
image at real draw size over a crop of a real minimap screenshot.
"""
import math
import os

from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.abspath(os.path.join(HERE, "..", "..", "..", "..", ".."))
OUT = os.path.join(HERE, "Final")

GRID = 64
SS = 16
TEX = 64
MASTER = 256
DRAW_SIZE = 32          # M_SizeXY in DA_MinimapIcon (Slate pixels)

# Colours sampled from T_MinimapIcon_IncomingWaveBadge.
OUTLINE = (22, 7, 5)
RING = (253, 48, 35)
PLATE = (119, 10, 6)
CREAM = (245, 235, 213)

OUTLINE_WIDTH = 2.2
SHADOW_BLUR = 1.6
SHADOW_OFFSET = (0.6, 1.2)
SHADOW_OPACITY = 0.6


class Art:
    def __init__(self):
        from PIL import ImageDraw
        self.img = Image.new("RGBA", (GRID * SS, GRID * SS), (0, 0, 0, 0))
        self.draw = ImageDraw.Draw(self.img)

    def rect(self, x0, y0, x1, y1, colour, radius=0.0):
        self.draw.rounded_rectangle([x0 * SS, y0 * SS, x1 * SS, y1 * SS], radius=radius * SS, fill=colour + (255,))

    def poly(self, points, colour):
        self.draw.polygon([(x * SS, y * SS) for x, y in points], fill=colour + (255,))

    def disc(self, cx, cy, r, colour):
        self.draw.ellipse([(cx - r) * SS, (cy - r) * SS, (cx + r) * SS, (cy + r) * SS], fill=colour + (255,))

    def finish(self):
        silhouette = self.img.getchannel("A")
        grown = silhouette.filter(ImageFilter.GaussianBlur(OUTLINE_WIDTH * SS * 0.55))
        outline_mask = grown.point(lambda v: 255 if v >= 26 else 0).filter(ImageFilter.GaussianBlur(SS * 0.25))
        shadow_mask = Image.new("L", self.img.size, 0)
        shadow_mask.paste(outline_mask, (int(SHADOW_OFFSET[0] * SS), int(SHADOW_OFFSET[1] * SS)))
        shadow_mask = shadow_mask.filter(ImageFilter.GaussianBlur(SHADOW_BLUR * SS))
        shadow_mask = shadow_mask.point(lambda v: int(v * SHADOW_OPACITY))
        out = Image.new("RGBA", self.img.size, (0, 0, 0, 0))
        out.paste(Image.new("RGBA", self.img.size, (0, 0, 0, 255)), (0, 0), shadow_mask)
        out.alpha_composite(Image.merge("RGBA", (*Image.new("RGB", self.img.size, OUTLINE).split(), outline_mask)))
        out.alpha_composite(self.img)
        return out


def train_icon():
    """Upright roundel; the locomotive faces right (side view), so the icon must not turn with the minimap."""
    art = Art()
    art.disc(32, 32, 26.5, RING)
    art.disc(32, 32, 22.5, PLATE)
    # Cab at the rear (left) with a roof overhang and a window.
    art.rect(13.5, 17.0, 25.5, 20.0, CREAM, radius=0.8)
    art.rect(15.0, 19.0, 24.5, 37.0, CREAM)
    art.rect(17.0, 21.8, 22.5, 27.2, PLATE, radius=0.6)
    # Boiler, steam dome, smokestack with its cap.
    art.rect(24.0, 24.5, 46.5, 36.0, CREAM, radius=4.5)
    art.disc(32.5, 24.8, 3.2, CREAM)
    art.rect(39.5, 17.5, 44.0, 26.0, CREAM)
    art.rect(38.3, 15.5, 45.2, 18.6, CREAM, radius=0.6)
    # Footplate and cow-catcher.
    art.rect(13.0, 35.5, 48.0, 38.8, CREAM)
    art.poly([(47.0, 35.5), (52.8, 42.5), (47.0, 42.5)], CREAM)
    # Driving wheels with dark hubs.
    for wheel_x in (20.0, 29.5, 39.0):
        art.disc(wheel_x, 42.0, 4.4, CREAM)
        art.disc(wheel_x, 42.0, 1.5, PLATE)
    return art.finish()


def clean_transparent(img):
    black = Image.new("RGBA", img.size, (0, 0, 0, 0))
    black.paste(img, (0, 0), img.getchannel("A").point(lambda v: 255 if v > 0 else 0))
    return black


def gpu_draw(canvas, texture, cx, cy, size):
    scale = texture.width / float(size)
    half = texture.width / 2.0
    coeffs = (scale, 0.0, half - cx * scale, 0.0, scale, half - cy * scale)
    canvas.alpha_composite(texture.transform(canvas.size, Image.AFFINE, coeffs, resample=Image.BILINEAR))


def proof(texture):
    """Real minimap crop with the survival wave marker beside the train icon, at 1x and 6x."""
    src = os.path.join(PROJECT, "Saved", "AgentNotes", "wave_ui_review", "marker_minimap_zoom.png")
    wave = os.path.join(PROJECT, "Saved", "AgentNotes", "wave_ui_review", "icon_src")
    patch = Image.open(src).convert("RGBA").crop((100, 190, 260, 270))
    if os.path.isdir(wave):
        chevron = Image.open(os.path.join(wave, "T_MinimapIcon_IncomingWave.png")).convert("RGBA")
        badge = Image.open(os.path.join(wave, "T_MinimapIcon_IncomingWaveBadge.png")).convert("RGBA")
        gpu_draw(patch, chevron, 40.3, 40.6, 32)
        gpu_draw(patch, badge, 40.3, 40.6, 32)
    gpu_draw(patch, texture, 110.4, 40.3, DRAW_SIZE)
    sheet = Image.new("RGBA", (patch.width * 6, patch.height * 7 + 10), (26, 27, 30, 255))
    sheet.paste(patch, (0, 0))
    sheet.paste(patch.resize((patch.width * 6, patch.height * 6), Image.NEAREST), (0, patch.height + 10))
    sheet.save(os.path.join(OUT, "proof_train_icon.png"))


def main():
    os.makedirs(OUT, exist_ok=True)
    big = train_icon()
    texture = clean_transparent(big.resize((TEX, TEX), Image.LANCZOS))
    texture.save(os.path.join(OUT, "T_MinimapIcon_Train.png"))
    clean_transparent(big.resize((MASTER, MASTER), Image.LANCZOS)).save(
        os.path.join(OUT, "T_MinimapIcon_Train_Master256.png"))
    proof(texture)
    print("written", OUT)


if __name__ == "__main__":
    main()
