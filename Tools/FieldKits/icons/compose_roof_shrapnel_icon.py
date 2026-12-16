"""Composes both roof shrapnel kit research icons from the game-mesh renders (render_roof_shrapnel_icon.py) in the
look of the Roof Grenade Launcher icon (compose_roof_grenade_icon.py option D: orange neon hex, cut-out PBR render,
launch flash at the muzzle). The compact kit gets one flash, the twin kit one per barrel.

    python compose_roof_shrapnel_icon.py [out_dir]
Writes T_TechIcon_FieldKitRoofShrapnel.png and T_TechIcon_FieldKitTwinRoofShrapnel.png (180 px), _540 previews and
RoofShrapnel_Compare.png (old vs new at 180 and 72 px).
"""
import json
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
# The grenade icon's hex, placement and flash helpers (its main() is left out).
_SOURCE = (HERE / "compose_roof_grenade_icon.py").read_text(encoding="utf-8")
_HELPERS = {"__name__": "roof_grenade_icon_helpers"}
exec(compile(_SOURCE[:_SOURCE.rindex("\nmain()")], "compose_roof_grenade_icon.py", "exec"), _HELPERS)  # noqa: S102
SS, SIZE = _HELPERS["SS"], _HELPERS["SIZE"]
hex_plate, place, hex_mask, muzzle_flash = (_HELPERS[name] for name in
                                            ("hex_plate", "place", "hex_mask", "muzzle_flash"))


def clip_inside_border(image):
    """Keeps the outer neon line clear (the grenade icon clips at the outer edge; this render fills more of the hex)."""
    alpha = Image.new("L", image.size, 0)
    alpha.paste(image.getchannel("A"), (0, 0), hex_mask(3.5))
    image.putalpha(alpha)
    return image

RENDERS = Path("D:/UE5Projects/RTS_Survival/Saved/FieldKits/RoofShrapnel/IconRenders")
OUT = Path(sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RoofShrapnel/Icons")
OLD = Path("D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons")

# kit: (texture name, render width on the 180 canvas, render centre, flash sizes per muzzle)
ICONS = {
    "compact": ("T_TechIcon_FieldKitRoofShrapnel", 162, (98, 97), (30,)),
    "twin": ("T_TechIcon_FieldKitTwinRoofShrapnel", 156, (112, 95), (22, 26)),
}


def compose(kit):
    name, width, centre, flash_sizes = ICONS[kit]
    render = Image.open(RENDERS / f"RoofShrapnel_{kit}.png").convert("RGBA")
    points = json.loads((RENDERS / f"RoofShrapnel_{kit}_points.json").read_text(encoding="utf-8"))
    canvas = hex_plate("orange")
    layer = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    # Scale by the whole render width (not the alpha box: the roof slice reaches the render's edges).
    framed = Image.new("RGBA", render.size, (0, 0, 0, 0))
    framed.alpha_composite(render)
    framed.putpixel((0, 0), (0, 0, 0, 1))
    framed.putpixel((render.width - 1, render.height - 1), (0, 0, 0, 1))
    to_canvas = place(layer, framed, width * SS, (centre[0] * SS, centre[1] * SS))
    for muzzle, forward, size in zip(points["muzzles"], points["forward"], flash_sizes):
        start, ahead = to_canvas(muzzle), to_canvas(forward)
        direction = (ahead[0] - start[0], ahead[1] - start[1])
        length = math.hypot(*direction)
        # Start a little ahead of the muzzle so the barrel's mouth stays visible.
        lead = 2 * SS / length
        muzzle_flash(layer, (start[0] + direction[0] * lead, start[1] + direction[1] * lead), direction, size * SS)
    canvas.alpha_composite(clip_inside_border(layer))
    return name, canvas


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    finals = {}
    for kit in ICONS:
        name, image = compose(kit)
        final = image.resize((SIZE, SIZE), Image.LANCZOS)
        final.save(OUT / f"{name}.png")
        image.resize((540, 540), Image.LANCZOS).save(OUT / f"{name}_540.png")
        finals[kit] = (name, final)
        print("wrote", OUT / f"{name}.png")
    sheet = Image.new("RGBA", (2 * 420 + 20, 470), (38, 38, 40, 255))
    draw = ImageDraw.Draw(sheet)
    for index, (kit, (name, final)) in enumerate(finals.items()):
        x = 20 + index * 420
        old = Image.open(OLD / f"{name}.png").convert("RGBA")
        draw.text((x, 8), f"{kit}: old | new", fill=(235, 235, 235, 255))
        sheet.alpha_composite(old, (x, 30))
        sheet.alpha_composite(final, (x + 200, 30))
        sheet.alpha_composite(old.resize((72, 72), Image.LANCZOS), (x + 54, 240))
        sheet.alpha_composite(final.resize((72, 72), Image.LANCZOS), (x + 254, 240))
        sheet.alpha_composite(final.resize((40, 40), Image.LANCZOS), (x + 270, 340))
    sheet.save(OUT / "RoofShrapnel_Compare.png")
    print("wrote", OUT / "RoofShrapnel_Compare.png")


main()
