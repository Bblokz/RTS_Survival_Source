"""Height picture of the map with what moves today. python overview.py [placed2.json]  -> Saved/Paris/living2/overview.png  (north right, west up = the game view)"""
import json, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
O = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/"
s = json.load(open(O + "survey.json"))
h = np.fromfile(O + "heights.f32", "f4").reshape(s["ny"], s["nx"])
K = 6
def px(x, y): return ((x - s["x0"]) / s["step"] * K, (y - s["y0"]) / s["step"] * K)
if __name__ == "__main__":
    v = np.clip((h + 500) / 3500, 0, 1)
    rgb = np.dstack([40 + 200 * v, 40 + 200 * v, 60 + 160 * v]); rgb[h < -200] = (30, 60, 90); rgb[h > 1600] = (240, 200, 120); rgb[h > 2400] = (255, 120, 80)
    im = Image.fromarray(rgb.astype("u1")).resize((s["nx"] * K, s["ny"] * K), Image.NEAREST); d = ImageDraw.Draw(im); f = ImageFont.truetype("arial.ttf", 15)
    L = json.load(open("D:/UE5Projects/RTS_Survival/MapDesigner/ParisCoop/paris_A.layout.json"))
    for t in L["features"]:
        if "at" in t and "g_" not in t["id"][:2]:
            x, y = px(*t["at"]); r = t.get("radius", t.get("build_radius", 300)) / s["step"] * K; d.ellipse((x - r, y - r, x + r, y + r), outline=(255, 255, 255)); d.text((x + 4, y), t["id"], font=f, fill=(255, 255, 255))
    for a in s["actors"]:
        if a[0].startswith("PAR_LIVING"):
            x, y = px(*a[2][:2]); d.ellipse((x - 4, y - 4, x + 4, y + 4), fill=(80, 255, 80)); d.text((x + 6, y - 8), a[0][11:-3][:6], font=f, fill=(120, 255, 120))
    for gx in range(-20000, 24000, 5000):
        x, _ = px(gx, 0); d.text((x, 2), str(gx), font=f, fill=(255, 255, 0)); d.line((x, 0, x, 20), fill=(255, 255, 0))
    for gy in range(-35000, 36000, 5000):
        _, y = px(0, gy); d.text((2, y), str(gy), font=f, fill=(255, 255, 0)); d.line((0, y, 1500, y), fill=(90, 90, 40))
    if len(sys.argv) > 1:
        for p in json.load(open(sys.argv[1]))["placed"]:
            x, y = px(*p["at"][:2]); d.rectangle((x - 4, y - 4, x + 4, y + 4), fill=(255, 60, 60)); d.text((x + 6, y - 8), p["label"][9:-3][:9], font=f, fill=(255, 140, 140))
            if "ellipse" in p:
                import math
                a, b = p["ellipse"]; c, q = math.cos(math.radians(p["yaw"])), math.sin(math.radians(p["yaw"]))
                pts = [px(p["at"][0] + a * math.cos(t) * c - b * math.sin(t) * q, p["at"][1] + a * math.cos(t) * q + b * math.sin(t) * c) for t in np.linspace(0, 6.2832, 80)]
                d.line(pts, fill=(255, 100, 255), width=2)
    im.save(O + "overview.png"); print(im.size, "above 16 m:", (h > 1600).mean(), "max", h.max())
