"""Heavy roof shrapnel cannon concept sheets (v01) from rh_render.py shots. python rh_sheets.py"""
import json
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = "D:/UE5Projects/RTS_Survival/Saved/RoofShrapnelHeavy/"
SHOTS, SCENES, OUT = ROOT + "shots/", ROOT + "scenes/", ROOT + "Concepts/v01/"
os.makedirs(OUT, exist_ok=True)
F = lambda s, b=False: ImageFont.truetype("C:/Windows/Fonts/" + ("arialbd.ttf" if b else "arial.ttf"), s)
BG, FG, DIM, ACC = (22, 22, 24), (235, 232, 226), (165, 160, 152), (170, 140, 60)
IDS = ["RH_A", "RH_B", "RH_C", "RH_D", "RH_E", "RH_F"]
COMMON = ("All: built from the wall shrapnel turret's own parts in the German roof paint (MI_RoofShrapnel), larger than today's kit "
          "(scale 0.38); new plates, cupola, pedestal and deck use the same atlas, no new textures. Shown on a King Tiger (turret roof) "
          "and a Jagdpanther (casemate roof); host vehicles still to be decided. Right in the comparison shot: today's kit on a Jagdpanzer IV/70.")


def fit(path, w, h, crop=None):
    im = Image.open(path).convert("RGB")
    if crop:
        im = im.crop(crop)
    return im.resize((w, h), Image.LANCZOS)


def label(d, xy, text, size=26):
    x, y = xy
    tw = d.textlength(text, font=F(size, True))
    d.rectangle((x, y, x + tw + 24, y + size + 14), fill=(0, 0, 0))
    d.text((x + 12, y + 6), text, font=F(size, True), fill=FG)


def wrap(d, text, x, y, width, size, fill):
    line = ""
    for w in text.split():
        if d.textlength(line + " " + w, font=F(size)) > width:
            d.text((x, y), line, font=F(size), fill=fill)
            y += size + 8
            line = w
        else:
            line = (line + " " + w).strip()
    d.text((x, y), line, font=F(size), fill=fill)


def sheet(did):
    spec = json.load(open(SCENES + did + ".json"))
    W, H = 2560, 1600
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, W, 96), fill=(32, 30, 30))
    d.rectangle((0, 92, W, 96), fill=ACC)
    d.text((30, 18), "%s  %s" % (did, spec["title"]), font=F(54, True), fill=FG)
    d.text((1150, 34), "Heavy roof shrapnel cannon - concept v01", font=F(28), fill=DIM)
    im.paste(fit(SHOTS + did + "_kt.png", 1600, 900), (30, 120))
    label(d, (44, 134), "King Tiger")
    for i, (v, t) in enumerate((("close", "Close-up from behind"), ("jp", "Jagdpanther"))):
        y = 120 + i * 455
        im.paste(fit(SHOTS + "%s_%s.png" % (did, v), 870, 440, (0, 60, 1920, 1000)), (1660, y))
        label(d, (1672, y + 10), t, 22)
    im.paste(fit(SHOTS + did + "_cmp.png", 870, 300, (0, 300, 1920, 960)), (1660, 1030))
    label(d, (1672, 1040), "Jagdpanther / King Tiger / today's kit", 22)
    y = 1050
    for line in spec["notes"]:
        d.text((40, y), line, font=F(32), fill=FG)
        y += 48
    wrap(d, COMMON, 40, H - 150, W - 80, 22, DIM)
    im.save(OUT + "%s_%s_sheet.png" % (did, spec["title"]))
    return spec


specs = {did: sheet(did) for did in IDS}
W, H = 2560, 1500
im = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(im)
d.text((30, 18), "Heavy roof shrapnel cannon - 6 designs for heavy German vehicles (pick one)", font=F(50, True), fill=FG)
d.text((30, 82), "Shown on a King Tiger; today's kit is scale 0.38 on the Hetzer and Jagdpanzer IV", font=F(28), fill=DIM)
for k, did in enumerate(IDS):
    x, y = 30 + (k % 3) * 840, 140 + (k // 3) * 680
    im.paste(fit(SHOTS + did + "_kt.png", 820, 520, (300, 150, 1620, 980)), (x, y))
    label(d, (x + 10, y + 10), "%s  %s" % (did, specs[did]["title"]), 24)
    d.text((x + 4, y + 530), specs[did]["notes"][0], font=F(23), fill=FG)
    d.text((x + 4, y + 562), specs[did]["notes"][3], font=F(23), fill=DIM)
im.save(OUT + "RoofShrapnelHeavy_concepts_v01.png")
print("sheets in", OUT)
