"""Draws the arena slots (German blue, Soviet red; vehicles dots, squads small dots, pits squares) on the site
captures and makes a contact sheet Saved/MenuBerlin/sites/sheet.png. Run with the host python (PIL)."""
import json
import math
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/MainMenu/BerlinBackdrop")
OUT = "D:/UE5Projects/RTS_Survival/Saved/MenuBerlin/sites"
PRESETS = {
    "street": dict(line_separation=5500.0, slot_spacing=1700.0, rank_spacing=1100.0, approach_distance=2400.0,
                   reinforcement_depth=1800.0),
    "square": dict(line_separation=7000.0, slot_spacing=2300.0, rank_spacing=1300.0, approach_distance=2800.0,
                   reinforcement_depth=2200.0),
}


def slots(centre, yaw, p):
    fwd = (math.cos(math.radians(yaw)), math.sin(math.radians(yaw)))
    right = (-fwd[1], fwd[0])
    out = []
    for side, sign in (("German", -1.0), ("Soviet", 1.0)):
        line = (centre[0] + fwd[0] * p["line_separation"] * 0.5 * sign, centre[1] + fwd[1] * p["line_separation"] * 0.5 * sign)
        away = (fwd[0] * sign, fwd[1] * sign)
        for kind, rank in (("Vehicle", 0.0), ("Squad", p["rank_spacing"]), ("Pit", -p["rank_spacing"] * 0.4)):
            depths = [0.0] if kind == "Pit" else [0.0, p["approach_distance"], p["reinforcement_depth"]]
            for index in range(5):
                if kind == "Pit" and index > 2:
                    continue
                ls = 0.0 if index == 0 else (1.0 if index % 2 == 1 else -1.0) * ((index + 1) // 2)
                lateral = ((ls * 1.7 + 0.5) if kind == "Pit" else ls) * p["slot_spacing"]
                for depth in depths:
                    d = rank + depth
                    out.append((side, kind, (line[0] + away[0] * d + right[0] * lateral, line[1] + away[1] * d + right[1] * lateral)))
    return out


def to_px(frame, wx, wy):
    # Top-down capture, camera yaw 0: image up = +X (north), image right = +Y (east).
    scale = frame["size"] / frame["width"]
    return (frame["size"] / 2 + (wy - frame["y"]) * scale, frame["size"] / 2 - (wx - frame["x"]) * scale)


def main(tag=""):
    frames = json.load(open(OUT + "/frames%s.json" % tag))
    tiles = []
    for name, frame in sorted(frames.items()):
        img = Image.open(OUT + "/" + frame["file"]).convert("RGB")
        draw = ImageDraw.Draw(img)
        cand = frame["cand"]
        p = dict(PRESETS[frame["preset"]], **frame.get("overrides", {}))
        for side, kind, (wx, wy) in slots((cand["x"], cand["y"]), cand["yaw"], p):
            px, py = to_px(frame, wx, wy)
            colour = (60, 140, 255) if side == "German" else (255, 60, 60)
            r = 9 if kind == "Vehicle" else 5
            if kind == "Pit":
                draw.rectangle([px - 7, py - 7, px + 7, py + 7], outline=colour, width=3)
            else:
                draw.ellipse([px - r, py - r, px + r, py + r], outline=colour, width=3)
        draw.rectangle([0, 0, 1024, 34], fill=(0, 0, 0))
        draw.text((8, 8), "%s  score %.2f  yaw %s  (%d, %d)" % (name, cand["score"], cand["yaw"], cand["x"], cand["y"]),
                  fill=(255, 255, 255))
        tiles.append(img.resize((512, 512)))
    cols = 4
    rows = (len(tiles) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * 512, rows * 512))
    for i, tile in enumerate(tiles):
        sheet.paste(tile, ((i % cols) * 512, (i // cols) * 512))
    sheet.save(OUT + "/sheet%s.png" % tag)
    print("sheet", OUT + "/sheet%s.png" % tag, len(tiles))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "")
