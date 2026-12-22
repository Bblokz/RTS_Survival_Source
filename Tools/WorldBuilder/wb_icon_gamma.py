"""Lifts the dark parts of the object pictures in Saved/WorldBuilder/icons; they are shown small on dark panels.
Run once after 'wb_icons.sh objects' and before wb_import_icons.py: a second run brightens them again. Needs Pillow.
Usage: wb_icon_gamma.py [start of the names], for example unit_ after 'wb_icons.sh units'."""
import glob
import os
import sys

from PIL import Image

FOLDER = "D:/UE5Projects/RTS_WorldBuilder/Saved/WorldBuilder/icons"
GAMMA = 0.68
PREFIX = sys.argv[1] if len(sys.argv) > 1 else ""
TABLE = [round(255 * (i / 255) ** GAMMA) for i in range(256)] * 3

for path in glob.glob(FOLDER + "/T_WB_" + PREFIX + "*.png"):
    name = os.path.basename(path)
    if name.startswith(("T_WB_Layer_", "T_WB_Landscape_")):
        continue
    Image.open(path).convert("RGB").point(TABLE).save(path)
