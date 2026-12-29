"""One contact sheet per film group from the stills, with the bars of the game: V:/RR_Velbert/cinema/stills/sheet_<group>.jpg

Under every picture stands the line that is spoken in the shot, so picture and words can be judged together, and the mean brightness of the picture between
the bars (0-255). The contract asks for 45 to 70; brightness.json lists every picture outside it. Fires and lamps that need the mission are missing.
"""
import json
import re
import textwrap
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
STILLS = Path("V:/RR_Velbert/cinema/stills")
GROUPS = "Opening LieFalls GunsMove Column LieBreaks Victory Defeat Death".split()
W, H, TEXT = 720, 405, 46
BRIGHT = (45, 70)


def main():
    films = json.loads((HERE / "shots.json").read_text(encoding="utf-8"))["source"]
    lines = {row["audio"]: row["subtitle"] for row in json.loads((HERE / "lines.json").read_text(encoding="utf-8"))["filmLines"]}
    font, measured = ImageFont.truetype("arial.ttf", 17), {}
    for group in GROUPS:
        rows = []
        for name, film in films.items():
            for i, shot in enumerate(film["Shots"]):
                paths = [STILLS / f"{name}_{i + 1}_{part}.png" for part in "abc"]
                if re.match(group, name) and all(path.exists() for path in paths):
                    rows.append((f"{name} {i + 1}, {shot['Seconds']:g} s: {lines.get(shot['VoiceLine'], 'no line')}", paths))
        if not rows:
            continue
        sheet = Image.new("RGB", (W * 3, (H + TEXT) * len(rows)), "black")
        pen = ImageDraw.Draw(sheet)
        for i, (text, paths) in enumerate(rows):
            for j, path in enumerate(paths):
                picture = Image.open(path).convert("RGB").resize((W, H), Image.LANCZOS)
                grey = np.asarray(picture.convert("L"), float)[round(H * 0.1):round(H * 0.9)]
                measured[path.stem] = [round(float(grey.mean())), round(float((grey < 12).mean()), 2)]
                bars = ImageDraw.Draw(picture)
                bars.rectangle((0, 0, W, round(H * 0.1)), fill="black")
                bars.rectangle((0, round(H * 0.9), W, H), fill="black")
                bars.text((8, 8), f"{measured[path.stem][0]}", font=font, fill="yellow")
                sheet.paste(picture, (W * j, (H + TEXT) * i + TEXT))
            pen.text((10, (H + TEXT) * i + 4), "\n".join(textwrap.wrap(text, 230)), font=font, fill="white")
        sheet.save(STILLS / f"sheet_{group}.jpg", quality=90)
        print(f"sheet_{group}.jpg", sheet.size)
    wrong = {name: row for name, row in measured.items() if not BRIGHT[0] <= row[0] <= BRIGHT[1] or row[1] > 0.1}
    (STILLS / "brightness.json").write_text(json.dumps({"all": measured, "outside": wrong}, indent=1), encoding="utf-8")
    print(f"{len(measured)} pictures measured, {len(wrong)} outside {BRIGHT} or with more than 10% black")


if __name__ == "__main__":
    main()
