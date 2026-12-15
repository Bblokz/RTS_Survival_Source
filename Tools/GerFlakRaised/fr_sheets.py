"""Raised German Flak 37 pit concept sheets (v01) from ../GerPakRaised/pr_render.py shots. python fr_sheets.py"""
import json
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = "D:/UE5Projects/RTS_Survival/Saved/GerPakRaised/"
SHOTS, SCENES = ROOT + "shots/", ROOT + "scenes/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/GerFlakRaised/Concepts/v01/"
os.makedirs(OUT, exist_ok=True)
F = lambda s, b=False: ImageFont.truetype("C:/Windows/Fonts/" + ("arialbd.ttf" if b else "arial.ttf"), s)
BG, FG, DIM, RED = (22, 22, 24), (235, 232, 226), (165, 160, 152), (170, 140, 60)
IDS = ("FL_A", "FL_B", "FL_C", "FL_D")
NOTES = {
    "FL_A": ["Round 1 m concrete plinth just wider than the bag ring, chamfered lip",
             "Six concrete steps with cheek walls continue the pit's rear entrance down",
             "Trench port moves from 5.6 m to 7.9 m behind the centre, still at ground level",
             "Most compact: about 12.3 m across (+ 1.9 m of steps)"],
    "FL_B": ["Octagonal plinth with battered faces (wider at the foot)",
             "Long concrete ramp out of the rear, kerbs and short hand rails",
             "Gun and crates can be run up and down; trench joins at the ramp's foot (9.5 m out)",
             "Heaviest look; the ramp makes the longest tail"],
    "FL_C": ["Two 50 cm terraces: the outer ring is a walkway and rifle fire step round the pit",
             "At the rear the terraces are the stair (half steps), no separate stair block",
             "Trench port at the outer terrace's foot, 8.4 m out",
             "Widest: about 16 m across"],
    "FL_D": ["Square plinth with chamfered corners, steel ammunition niches in both flanks",
             "The trench runs INTO a concrete-lined cut in the rear face",
             "A short stair at the inner end of the cut climbs to the deck; rails along the cut",
             "Port stays close (6.5 m out, the plinth face); about 13 x 13 m"],
}
COMMON = ("All: the game's SM_GerPit_Flak with its sandbags and the Flak 37 crew Blueprint at 1 m, on M_GerCamoConcretePalet_Atlas "
          "concrete; no new shaders or textures. Trench shown = the pit's own trench neck + two field trench kit pieces on the moved "
          "TrenchPort_Rear (still z 0, yaw 180), so the trench tools keep joining it.")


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
    words, line = text.split(), ""
    for w in words:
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
    d.rectangle((0, 92, W, 96), fill=RED)
    d.text((30, 18), "%s  %s" % (did, spec["title"]), font=F(54, True), fill=FG)
    d.text((1000, 34), "German Flak 37 pit on 1 m of concrete - trench port kept - concept v01", font=F(28), fill=DIM)
    im.paste(fit(SHOTS + did + "_rts.png", 1600, 900), (30, 120))
    label(d, (44, 134), "RTS camera")
    for i, (v, t) in enumerate((("access", "Back: steps/ramp and the trench on the port"), ("enemy", "Enemy side"))):
        y = 120 + i * 455
        im.paste(fit(SHOTS + "%s_%s.png" % (did, v), 870, 440, (0, 120, 1920, 1080)), (1660, y))
        label(d, (1672, y + 10), t, 22)
    im.paste(fit(SHOTS + did + "_side.png", 870, 190, (0, 330, 1920, 750)), (1660, 1030))
    label(d, (1672, 1040), "Side", 22)
    y = 1050
    for line in NOTES[did]:
        d.text((40, y), line, font=F(32), fill=FG)
        y += 48
    wrap(d, COMMON, 40, H - 130, W - 80, 22, DIM)
    im.save(OUT + "%s_%s_sheet.png" % (did, spec["title"]))
    return spec["title"]


titles = {did: sheet(did) for did in IDS}
W, H = 2560, 1560
im = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(im)
d.text((30, 18), "Raised German Flak 37 pit - 4 versions on 1 m of German concrete (pick one)", font=F(50, True), fill=FG)
d.text((30, 82), "Sandbags and all lifted 1 m; each keeps a way down to the ground-level trench port at the back",
       font=F(28), fill=DIM)
for k, did in enumerate(IDS):
    x, y = 30 + (k % 2) * 1260, 140 + (k // 2) * 705
    im.paste(fit(SHOTS + did + "_rts.png", 760, 428), (x, y))
    im.paste(fit(SHOTS + did + "_access.png", 480, 428, (300, 250, 1620, 1000)), (x + 765, y))
    label(d, (x + 12, y + 12), "%s  %s" % (did, titles[did]))
    d.text((x + 6, y + 440), NOTES[did][0], font=F(24), fill=FG)
    d.text((x + 6, y + 474), NOTES[did][2], font=F(24), fill=DIM)
im.save(OUT + "GerFlakRaised_concepts_v01.png")
print("sheets in", OUT)
