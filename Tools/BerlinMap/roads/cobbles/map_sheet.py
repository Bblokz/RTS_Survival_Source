import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import numpy as np
d=Path("shots")/sys.argv[1]; keys=sys.argv[3:]
F=ImageFont.truetype("arial.ttf",44); out=Image.new("RGB",(3210,910*len(keys)))
for r,k in enumerate(keys):
    m=[]
    for c,w in enumerate(("before","after")):
        i=Image.open(d/f"{k}_{w}.png").convert("RGB"); m.append(np.asarray(i,float)[250:650,500:1100].mean())
        ImageDraw.Draw(i).text((20,15),("Before" if c==0 else "Now, version A"),font=F,fill="white",stroke_width=3,stroke_fill="black")
        out.paste(i,(c*1610,r*910))
    print(k,"brightness %+.1f%%"%(100*(m[1]/m[0]-1)))
out.save(d/sys.argv[2],quality=90)
