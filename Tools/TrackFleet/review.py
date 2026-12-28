"""python review.py <out.jpg> <Gear> [Gear...]: the preview pictures of some gears on one sheet, for the quality check."""
import sys
from PIL import Image, ImageDraw
G = "D:/UE5Projects/RTS_Survival/Source/Tools/TrackFleet/gears/%s/%s.png"
rows = []
for gear in sys.argv[2:]:
    row, x = Image.new("RGB", (1500, 480), "white"), 0
    a = Image.open(G % (gear, "link")).convert("RGB").resize((696, 480))
    b = Image.open(G % (gear, "whole")).convert("RGB")
    b = b.resize((804, 804 * b.height // b.width))
    c = Image.open(G % (gear, "side")).convert("RGB")
    k = min(804 / c.width, (480 - b.height) / c.height)
    row.paste(a, (0, 0)); row.paste(b, (696, 0)); row.paste(c.resize((int(c.width * k), int(c.height * k))), (696, b.height))
    ImageDraw.Draw(row).text((300, 4), gear, fill=(255, 0, 0))
    rows.append(row)
sheet = Image.new("RGB", (1500, 480 * len(rows)))
for i, row in enumerate(rows):
    sheet.paste(row, (0, 480 * i))
sheet.save(sys.argv[1], quality=84)
