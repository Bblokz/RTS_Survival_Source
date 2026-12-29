import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
d=Path("shots")/sys.argv[1]; V=sys.argv[2].split(","); view=sys.argv[3]; keys=sys.argv[5:]
N={"before":"Before","thin":"Thin","wide":"Wide","full":"Wide + ground relief"}
W,H=(1000,562); F=ImageFont.truetype("arial.ttf",32)
o=Image.new("RGB",((W+8)*len(V),(H+8)*len(keys)))
for r,k in enumerate(keys):
    for c,v in enumerate(V):
        i=Image.open(d/f"{k}_{view}_{v}.png").convert("RGB").resize((W,H),3)
        ImageDraw.Draw(i).text((14,10),N.get(v,v),font=F,fill="white",stroke_width=3,stroke_fill="black"); o.paste(i,(c*(W+8),r*(H+8)))
o.save(d/sys.argv[4],quality=90)
