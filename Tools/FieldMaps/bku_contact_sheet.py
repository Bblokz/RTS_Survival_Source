"""Before/after contact sheet of the Field_BerlinKanal polish rounds.

    python Source/Tools/FieldMaps/bku_contact_sheet.py [final_tag]      -> Saved/FieldMaps/BerlinKanal/polish/berlin_kanal_polish_before_after.png

Left column = before polishing (r0 top; r1b far views, the round-1 state re-shot with the full renderer: r0's far views
were scene captures without shadows), right column = after the last round, same cameras. A strip of gameplay-camera
views (52 m arm, real shadows) of the final state at the bottom.
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

POLISH = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/polish/"


def font(size, bold=False):
    try:
        return ImageFont.truetype("arialbd.ttf" if bold else "arial.ttf", size)
    except OSError:
        return ImageFont.load_default()


def main():
    final = sys.argv[1] if len(sys.argv) > 1 else "final"
    pairs = [("top", POLISH + "r0/top.png", POLISH + final + "/top.png")]
    for name in ("bridge", "quay_ambush", "warehouse_road", "exit_bend", "lock", "rail_bridge"):
        pairs.append((name, POLISH + "r1b/%s.png" % name, POLISH + "%s/%s.png" % (final, name)))
    game = ["g_tram_depot", "g_quay_flak", "g_bridgehead_s", "g_bridgehead_n", "g_yard_train", "g_hill_crown",
            "g_battery_pits", "g_lock", "g_warehouse_road", "g_bridge", "g_amb_weir", "g_amb_bend"]
    W, H = 900, 506
    pad, head = 16, 70
    rows = len(pairs)
    gcols, gw, gh = 4, 450, 253
    grows = (len(game) + gcols - 1) // gcols
    sheet = Image.new("RGB", (2 * W + 3 * pad, head + rows * (H + 40) + 60 + grows * (gh + 30) + pad), (24, 24, 26))
    d = ImageDraw.Draw(sheet)
    d.text((pad, 18), "Field_BerlinKanal polish: before (left) / after 3 rounds + final pass (right)", font=font(32, True),
           fill=(240, 236, 228))
    y = head
    for name, before, after in pairs:
        for k, path in enumerate((before, after)):
            x = pad + k * (W + pad)
            if os.path.exists(path):
                im = Image.open(path).convert("RGB")
                if name == "top":
                    im = im.resize((H, H)).crop((0, 0, H, H))
                    canvas = Image.new("RGB", (W, H), (24, 24, 26))
                    canvas.paste(im, ((W - H) // 2, 0))
                    im = canvas
                else:
                    im = im.resize((W, H))
                sheet.paste(im, (x, y + 30))
            d.text((x, y + 4), "%s - %s" % (name, "before" if k == 0 else "after"), font=font(20, True),
                   fill=(240, 180, 50) if k else (180, 176, 168))
        y += H + 40
    d.text((pad, y + 10), "after, from the gameplay camera (52 m arm, real shadows):", font=font(22, True),
           fill=(240, 236, 228))
    y += 50
    for i, name in enumerate(game):
        path = POLISH + "%s/%s.png" % (final, name)
        x = pad + (i % gcols) * (gw + pad)
        yy = y + (i // gcols) * (gh + 30)
        if os.path.exists(path):
            sheet.paste(Image.open(path).convert("RGB").resize((gw, gh)), (x, yy + 24))
        d.text((x, yy + 2), name[2:], font=font(18, True), fill=(200, 196, 188))
    out = POLISH + "berlin_kanal_polish_before_after.png"
    sheet.save(out)
    print(out, sheet.size)


if __name__ == "__main__":
    main()
