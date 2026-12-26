"""birdtest_sheet.py: cuts the eight test flocks out of the bird test pictures (both starts, all frames at the lowest settings and 50 %), one row per material."""
import math, sys
from PIL import Image, ImageDraw
R = "D:/UE5Projects/RTS_Survival/Saved/"; N = ["0 shared material", "1 present: speed+option", "2 speed only", "3 option only", "4 speed backwards", "5 speed double", "6 see-through after blur", "7 see-through before DOF"]
CAM, PITCH, F = (13000.0, 25424.0, 4199.0), math.radians(58), 800.0


def pixel(x, y, z):
    dx, dy, dz = x - CAM[0], y - CAM[1], z - CAM[2]; depth = -dy * math.cos(PITCH) - dz * math.sin(PITCH); up = -dy * math.sin(PITCH) + dz * math.cos(PITCH)
    return 800 + F * dx / depth, 450 - F * up / depth, F / depth


if __name__ == "__main__":
    frames = [("low", ""), ("low", "_var1"), ("low", "_var2"), ("low", "_var9"), ("high", ""), ("high", "_var1"), ("high", "_var2"), ("high", "_var9")]
    if len(sys.argv) > 1: frames = [(s, "_var%s" % v if v != "0" else "") for s, v in (a.split(":") for a in sys.argv[2:])]
    w, h = 300, 215; W = Image.new("RGB", (w * len(frames), (h + 14) * 8)); d = ImageDraw.Draw(W); pics = [Image.open(R + "PerfAudit/Shots/birdtest_%s_view0%s.png" % f).convert("RGB") for f in frames]
    for i in range(8):
        px, py, s = pixel(13000 - 3450 + 2300 * (i % 4), 21700 + 2000 * (i // 4), 1450); a, b = 1000 * s, 1000 * s * h / w
        for j, p in enumerate(pics):
            W.paste(p.crop((int(px - a), int(py - b), int(px + a), int(py + b))).resize((w - 4, h), 0), (j * w, i * (h + 14) + 14)); d.text((j * w + 3, i * (h + 14) + 1), "%s | %s%s" % (N[i], *frames[j]), fill=(255, 255, 0))
    out = R + "Paris/living2/shots/" + (sys.argv[1] if len(sys.argv) > 1 else "sheet_birdtest.png"); W.save(out); print(out, W.size)
