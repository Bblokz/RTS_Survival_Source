"""Composes the Rifle-Grenade Gunner kit research icon from the game-mesh render (render_rifle_grenade_gunner_icon.py)
in the look of the other kit icons (compose_roof_grenade_icon.py: orange neon hex, cut-out PBR render, launch flash
at the Schiessbecher cup).

    python compose_rifle_grenade_gunner_icon.py [out_dir]
Writes T_TechIcon_FieldKitRifleGrenadeGunner.png (180 px) and a _540 preview.
"""
import json
import math
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
_SOURCE = (HERE / "compose_roof_grenade_icon.py").read_text(encoding="utf-8")
_HELPERS = {"__name__": "roof_grenade_icon_helpers"}
exec(compile(_SOURCE[:_SOURCE.rindex("\nmain()")], "compose_roof_grenade_icon.py", "exec"), _HELPERS)  # noqa: S102
SS, SIZE = _HELPERS["SS"], _HELPERS["SIZE"]
hex_plate, place, hex_mask, muzzle_flash = (_HELPERS[name] for name in
                                            ("hex_plate", "place", "hex_mask", "muzzle_flash"))

RENDERS = Path("D:/UE5Projects/RTS_Survival/Saved/FieldKits/RifleGrenadeGunner/IconRenders")
OUT = Path(sys.argv[1] if len(sys.argv) > 1 else str(HERE))
NAME = "T_TechIcon_FieldKitRifleGrenadeGunner"
# Render width on the 180 canvas, its centre, the flash size.
WIDTH, CENTRE, FLASH = 128, (98, 108), 22


def main():
    render = Image.open(RENDERS / "RifleGrenadeGunner.png").convert("RGBA")
    points = json.loads((RENDERS / "RifleGrenadeGunner_points.json").read_text(encoding="utf-8"))
    canvas = hex_plate("orange")
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    framed = Image.new("RGBA", render.size, (0, 0, 0, 0))
    framed.alpha_composite(render)
    framed.putpixel((0, 0), (0, 0, 0, 1))
    framed.putpixel((render.width - 1, render.height - 1), (0, 0, 0, 1))
    to_canvas = place(layer, framed, WIDTH * SS, (CENTRE[0] * SS, CENTRE[1] * SS))
    start, ahead = to_canvas(points["muzzles"][0]), to_canvas(points["forward"][0])
    direction = (ahead[0] - start[0], ahead[1] - start[1])
    lead = 2 * SS / math.hypot(*direction)
    muzzle_flash(layer, (start[0] + direction[0] * lead, start[1] + direction[1] * lead), direction, FLASH * SS)
    alpha = Image.new("L", layer.size, 0)
    alpha.paste(layer.getchannel("A"), (0, 0), hex_mask(3.5))
    layer.putalpha(alpha)
    canvas.alpha_composite(layer)
    OUT.mkdir(parents=True, exist_ok=True)
    canvas.resize((SIZE, SIZE), Image.LANCZOS).save(OUT / f"{NAME}.png")
    canvas.resize((540, 540), Image.LANCZOS).save(RENDERS / f"{NAME}_540.png")
    print("wrote", OUT / f"{NAME}.png")


main()
