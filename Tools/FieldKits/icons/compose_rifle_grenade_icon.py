"""Composes the Schiessbecher rifle-grenade field kit research icon in the shared kit look (180 px neon hex, cut-out
render). The render comes from Source/Tools/RifleGrenade/render_rifle_grenade_icon.py (icon_render.png, transparent
film); the hex plate and helpers come from compose_burrower_stg44_icon.py so all kit icons share one plate.

    python compose_rifle_grenade_icon.py
Writes T_TechIcon_FieldKitRifleGrenade.png (180 px) next to this script and a 540 px preview to Saved/FieldKits/Icons.
"""
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
RENDER = Path("D:/UE5Projects/RTS_Survival/Saved/RifleGrenade/final/icon_render.png")
PREVIEW_DIR = Path("D:/UE5Projects/RTS_Survival/Saved/FieldKits/Icons")
# The raised rifle runs corner to corner; its bbox width on the 180 px icon and its centre.
RIFLE_BOX_WIDTH = 118
RIFLE_CENTRE = (90, 92)

source = (HERE / "compose_burrower_stg44_icon.py").read_text(encoding="utf-8")
shared = {}
exec(source.rsplit("\nmain()", 1)[0], shared)  # noqa: S102 - the shared helpers, without running that script's main
SS, SIZE, CANVAS = shared["SS"], shared["SIZE"], shared["CANVAS"]


def main():
    canvas = shared["hex_plate"]("blue")
    render = Image.open(RENDER).convert("RGBA")
    # Lift the dark gun metal a little so it reads on the blue plate (same treatment as the Zeiss icon).
    unit = Image.eval(render.convert("RGB"), lambda v: max(0, min(255, int((v - 110) * 1.12 + 128))))
    unit.putalpha(render.getchannel("A"))
    layer = Image.new("RGBA", (CANVAS, CANVAS), (0, 0, 0, 0))
    shared["place_unit"](layer, unit, RIFLE_BOX_WIDTH * SS, (RIFLE_CENTRE[0] * SS, RIFLE_CENTRE[1] * SS))
    canvas.alpha_composite(shared["clip_to_frame"](layer))
    final = canvas.resize((SIZE, SIZE), Image.LANCZOS)
    final.save(HERE / "T_TechIcon_FieldKitRifleGrenade.png")
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    canvas.resize((540, 540), Image.LANCZOS).save(PREVIEW_DIR / "T_TechIcon_FieldKitRifleGrenade_540.png")
    print("wrote", HERE / "T_TechIcon_FieldKitRifleGrenade.png")


main()
