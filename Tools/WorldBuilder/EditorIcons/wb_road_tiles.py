"""Cuts the pictures of the road kinds for the road panel out of the road textures.

python wb_road_tiles.py <folder>: the folder holds what gen_variants.py of the ground paths writes (Gravel, TwoTrack, Footpath).
"""
import math
import os
import random
import sys
from PIL import Image, ImageDraw, ImageFilter

SOURCE = "D:/Blender/BlenderProjects/BlenderTanks/GroundPath"
PATHS = sys.argv[1]
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Icons")
GRASS = (74, 82, 44)
SIZE = 128
# name: (texture, brightness)
KINDS = {
    "RoadAsphalt": ("out_road/T_GroundPath_Road_BC.png", 1.25),
    "RoadWornAsphalt": ("out_road/T_GroundPath_Road_BC.png", 1.15),
    "RoadCobbles": ("out_berlinlane/T_GroundPath_BerlinSett_BC.png", 1.25),
    "RoadGravel": (PATHS + "/T_GroundPath_Gravel_BC.png", 1.15),
    "RoadCartTrack": (PATHS + "/T_GroundPath_TwoTrack_BC.png", 1.15),
    "RoadFootpath": (PATHS + "/T_GroundPath_Footpath_BC.png", 1.15),
}


def add_cracks(part):
    """The material draws the cracks; here a few wide ones stand for them, so they show at this size."""
    line = ImageDraw.Draw(part)
    chance = random.Random(4)
    for _ in range(9):
        x, y = chance.uniform(0.15, 0.85) * part.width, chance.uniform(0, 1) * part.height
        way = chance.uniform(0, 6.28)
        for _ in range(14):
            way += chance.uniform(-0.7, 0.7)
            to = (x + 45 * math.cos(way), y + 45 * math.sin(way))
            line.line([(x, y), to], fill=(50, 48, 45, 255), width=chance.randint(5, 10))
            x, y = to
    return part


def make(name, texture, gain):
    picture = Image.open(os.path.join(SOURCE, texture)).convert("RGBA")
    wide = picture.width
    part = picture.crop((0, 0, wide, wide))
    ground = Image.new("RGBA", part.size, GRASS + (255,))
    if name == "RoadWornAsphalt":
        part = add_cracks(part)
    ground.alpha_composite(part)
    tile = ground.convert("RGB").resize((SIZE, SIZE), Image.LANCZOS).filter(ImageFilter.UnsharpMask(1, 60, 2))
    tile = tile.point(lambda v: min(255, int(v * gain)))
    tile.convert("RGBA").save(os.path.join(OUT, "T_WB_%s.png" % name))
    print(name)


if __name__ == "__main__":
    for key, (path, brightness) in KINDS.items():
        make(key, path, brightness)
