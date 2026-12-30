"""python sheet.py OUT.png COLUMNS picture.png ...   puts pictures together for looking at them."""
import sys
from PIL import Image
out, cols, names = sys.argv[1], int(sys.argv[2]), sys.argv[3:]; w = 1920 // cols; h = int(w * .5625); s = Image.new("RGB", (w * cols, h * -(-len(names) // cols)))
for k, n in enumerate(names): s.paste(Image.open(n).convert("RGB").resize((w, h)), (k % cols * w, k // cols * h))
s.save(out)
