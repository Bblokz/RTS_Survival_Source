"""One contact sheet per film group from the stills, with the bars of the game: Saved/Warsaw/cinema/stills/sheet_<group>.jpg

Under every picture stands the line that is spoken in the shot, so picture and words can be judged together.
"""
import json
import re
import textwrap
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
STILLS = HERE.parents[3] / "Saved/Warsaw/cinema/stills"
GROUPS = "Opening Landing Joined Fallen SecondWay Breach Victory Defeat".split()
W, H, TEXT = 720, 405, 46


def main():
    films = json.loads((HERE / "shots.json").read_text(encoding="utf-8"))["source"]
    lines = {row["audio"]: row["subtitle"] for row in json.loads((HERE / "lines.json").read_text(encoding="utf-8"))["filmLines"]}
    font = ImageFont.truetype("arial.ttf", 17)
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
                bars = ImageDraw.Draw(picture)
                bars.rectangle((0, 0, W, round(H * 0.1)), fill="black")
                bars.rectangle((0, round(H * 0.9), W, H), fill="black")
                sheet.paste(picture, (W * j, (H + TEXT) * i + TEXT))
            pen.text((10, (H + TEXT) * i + 4), "\n".join(textwrap.wrap(text, 230)), font=font, fill="white")
        sheet.save(STILLS / f"sheet_{group}.jpg", quality=90)
        print(f"sheet_{group}.jpg", sheet.size)


if __name__ == "__main__":
    main()
