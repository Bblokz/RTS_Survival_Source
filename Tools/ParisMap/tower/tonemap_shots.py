"""EXR pictures of tower_test.shots() -> PNG, plus a contact sheet: python tonemap_shots.py <folder with .exr>"""
import os
import sys

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/FieldMaps")
import dfs_tonemap  # noqa: E402
import cv2  # noqa: E402
import numpy as np  # noqa: E402

folder = sys.argv[1].rstrip("/\\") + "/"
tiles = []
for n in sorted(os.listdir(folder)):
    if n.endswith(".exr"):
        dfs_tonemap.tonemap(folder + n)
        img = cv2.resize(cv2.imread(folder + n[:-4] + ".png"), (640, 360), interpolation=cv2.INTER_AREA)
        cv2.putText(img, n[:-4], (8, 24), cv2.FONT_HERSHEY_SIMPLEX, 0.7, (255, 255, 255), 2)
        tiles.append(img)
while len(tiles) % 3:
    tiles.append(np.zeros_like(tiles[0]))
cv2.imwrite(folder + "sheet.jpg", np.vstack([np.hstack(tiles[i:i + 3]) for i in range(0, len(tiles), 3)]))
print("ok", len(tiles))
