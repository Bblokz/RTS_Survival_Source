"""python measure_brightness.py <picture> x0 y0 x1 y1 [x0 y0 x1 y1 ...]: mean sRGB brightness (Rec. 709 weights, 0-255), mean colour and spread of boxes."""
import sys
import numpy as np
from PIL import Image
picture = np.asarray(Image.open(sys.argv[1]).convert("RGB"), dtype=float)
print("size", picture.shape[1], picture.shape[0], "whole picture", round(float((picture @ [.2126, .7152, .0722]).mean()), 1))
numbers = list(map(int, sys.argv[2:]))
for n in range(0, len(numbers), 4):
    x0, y0, x1, y1 = numbers[n:n + 4]
    box = picture[y0:y1, x0:x1].reshape(-1, 3)
    light = box @ [.2126, .7152, .0722]
    print((x0, y0, x1, y1), "brightness %.1f" % light.mean(), "rgb", box.mean(0).round().astype(int).tolist(), "spread %.1f" % light.std())
