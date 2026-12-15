"""Composes the Zeiss night optics field kit research icon in the shared kit look (180 px neon hex, cut-out render).
The render comes from Source/Tools/WeaponOptics/build_zeiss_meshes.py (icon_StG44.png, transparent film); the hex
plate and helpers come from compose_burrower_stg44_icon.py so all kit icons share one plate.

    python compose_zeiss_optics_icon.py
Writes T_TechIcon_FieldKitZeissOptics.png (180 px) next to this script and a 540 px preview to Saved/FieldKits/Icons.
"""
from pathlib import Path

from PIL import Image, ImageChops

HERE = Path(__file__).resolve().parent
RENDER = Path("D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/WeaponOptics/final/icon_StG44.png")
PREVIEW_DIR = Path("D:/UE5Projects/RTS_Survival/Saved/FieldKits/Icons")
# Gun width on the 180 px icon and its centre; the beam runs off to the right and is clipped by the hex.
GUN_BOX_WIDTH = 150
GUN_CENTRE = (92, 96)
# The beam is additive light: colour with zero alpha in the render. Its red channel becomes its coverage here.
BEAM_OPACITY = 0.7
# Fade the beam out over this last share of the render width, so the render's edge never shows as a hard line.
BEAM_FADE_SHARE = 0.4

source = (HERE / "compose_burrower_stg44_icon.py").read_text(encoding="utf-8")
shared = {}
exec(source.rsplit("\nmain()", 1)[0], shared)  # noqa: S102 - the shared helpers, without running that script's main
SS, SIZE, CANVAS = shared["SS"], shared["SIZE"], shared["CANVAS"]


def main():
    canvas = shared["hex_plate"]("blue")
    render = Image.open(RENDER).convert("RGBA")
    colour = Image.eval(render.convert("RGB"), lambda v: max(0, min(255, int((v - 110) * 1.12 + 118))))
    unit = colour.copy()
    beam_alpha = render.getchannel("R").point(lambda v: int(v * BEAM_OPACITY))
    fade_start = render.width * (1.0 - BEAM_FADE_SHARE)
    fade = Image.new("L", render.size, 0)
    fade.putdata([int(255 * max(0.0, min(1.0, (render.width - x) / (render.width - fade_start))))
                  for _ in range(render.height) for x in range(render.width)])
    beam_alpha = ImageChops.multiply(beam_alpha, fade)
    unit.putalpha(ImageChops.lighter(render.getchannel("A"), beam_alpha))
    layer = Image.new("RGBA", (CANVAS, CANVAS), (0, 0, 0, 0))
    shared["place_unit"](layer, unit, GUN_BOX_WIDTH * SS, (GUN_CENTRE[0] * SS, GUN_CENTRE[1] * SS))
    canvas.alpha_composite(shared["clip_to_frame"](layer))
    final = canvas.resize((SIZE, SIZE), Image.LANCZOS)
    final.save(HERE / "T_TechIcon_FieldKitZeissOptics.png")
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    canvas.resize((540, 540), Image.LANCZOS).save(PREVIEW_DIR / "T_TechIcon_FieldKitZeissOptics_540.png")
    print("wrote", HERE / "T_TechIcon_FieldKitZeissOptics.png")


main()
