"""Prints FAILED for pictures whose middle is black: a match can run well behind a black screen.
Usage: wb_black_check.py <folder>. The picture of the first seconds, before the fog of war opens, is left out."""
import glob
import os
import sys

from PIL import Image

DARKEST_MEAN = 12

for path in sorted(glob.glob(os.path.join(sys.argv[1], "*.png"))):
    name = os.path.basename(path)
    if name == "match_start.png":
        continue
    image = Image.open(path).convert("L")
    width, height = image.size
    middle = image.crop((width // 4, height // 4, 3 * width // 4, 3 * height // 4))
    mean = middle.resize((1, 1), Image.BOX).getpixel((0, 0))
    print("picture %s %s brightness=%d" % ("ok" if mean > DARKEST_MEAN else "FAILED black", name, mean))
