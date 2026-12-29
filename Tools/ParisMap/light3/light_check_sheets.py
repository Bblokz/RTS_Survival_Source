"""Contact sheets of the whole-map check -> Saved/Paris/light3/check_*.jpg"""
import sys
from PIL import Image, ImageDraw, ImageFont
R = sys.argv[1]; O = sys.argv[2]
G = {"bases_crowns": ["base1", "base2", "soviet", "tower", "tower_entrance", "invalides", "invalides_entrance", "bridge", "2_arc"], "places": ["bir_hakeim", "river", "metro_south", "metro_north", "kleber", "court", "field", "1_street", "low"],
     "edges_films": ["edge_north", "edge_south", "edge_east", "edge_west", "film_river", "film_tower", "film_arc"], "moving": ["zoom_1", "zoom_2", "zoom_3", "zoom_4", "pan_1", "pan_2", "pan_3"]}
f = ImageFont.truetype("C:/Windows/Fonts/segoeuib.ttf", 26)
for name, views in G.items():
    s = Image.new("RGB", (3 * 960 + 16, 3 * 540 + 16), (255, 255, 255)); d = ImageDraw.Draw(s)
    for i, v in enumerate(views):
        x, y = (i % 3) * 968, (i // 3) * 548; s.paste(Image.open(R + v + "_B.png").convert("RGB").resize((960, 540), Image.LANCZOS), (x, y)); d.rectangle((x, y, x + d.textlength(v, font=f) + 20, y + 38), fill=0); d.text((x + 10, y), v, font=f, fill=(255, 255, 255))
    s.save(O + "check_%s.jpg" % name, quality=90)
