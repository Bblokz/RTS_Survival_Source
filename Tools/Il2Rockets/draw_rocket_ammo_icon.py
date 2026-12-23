"""Draws T_6Rocket.png: the Il-2's six wing rockets for the ammo bar, in the style of T_9Bomb (one column per round)."""
import sys
from PIL import Image, ImageDraw

W, H, COUNT, SS = 1334, 348, 6, 4
GREEN, BLACK = (2, 238, 76, 211), (0, 10, 1, 249)


def draw_rocket(d, cx):
    line = 11 * SS
    def shape(points):
        d.polygon(points, fill=GREEN)
        d.line(points + [points[0], points[1]], fill=BLACK, width=line, joint="curve")
    def y(v): return v * SS
    body, fin = 27 * SS, 66 * SS
    # Nose down, like the bombs: fins first, then the body over them.
    for side in (-1, 1):
        shape([(cx, y(40)), (cx + side * fin, y(20)), (cx + side * fin, y(82)), (cx, y(122))])
    shape([(cx - body, y(30)), (cx + body, y(30)), (cx + body, y(255)), (cx - body, y(255))])
    shape([(cx - body, y(255)), (cx + body, y(255)), (cx + 13 * SS, y(312)), (cx, y(330)), (cx - 13 * SS, y(312))])
    for band in (112, 222):
        d.line([(cx - body, y(band)), (cx + body, y(band))], fill=BLACK, width=line)


image = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
draw = ImageDraw.Draw(image)
for index in range(COUNT):
    draw_rocket(draw, int((index + 0.5) * W * SS / COUNT))
image.resize((W, H), Image.LANCZOS).save(sys.argv[1])
