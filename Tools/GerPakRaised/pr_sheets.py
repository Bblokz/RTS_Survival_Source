"""Compose the raised Pak 40 pit concept sheets from pr_render.py shots. python pr_sheets.py"""
import json
import os
import sys
from PIL import Image, ImageDraw, ImageFont

ROOT = "D:/UE5Projects/RTS_Survival/Saved/GerPakRaised/"
SHOTS, SCENES, OUT = ROOT + "shots/", ROOT + "scenes/", ROOT + "Concepts/v01/"
os.makedirs(OUT, exist_ok=True)
F = lambda s, b=False: ImageFont.truetype("C:/Windows/Fonts/" + ("arialbd.ttf" if b else "arial.ttf"), s)
BG, FG, DIM, RED = (22, 22, 24), (235, 232, 226), (165, 160, 152), (170, 140, 60)
NOTES = {
    "A": ["Deck at 2.4 m on a round earth mound (field trench bank material)",
          "Timber revetment posts + rails hold the crown under the pit's own bags",
          "Earth ramp with plank treads at the back: crew walk up, gun can be hauled up",
          "Cheapest look, reads as fieldwork; big footprint (25 m with the ramp)"],
    "B": ["Deck at 2.6 m on an octagonal log crib (Blockbau) filled with earth",
          "Logs overrun the corners alternately, corner posts, plank rim round the pit",
          "Timber stair with steel hand rails at the back",
          "German sandbag splinter walls round the crib foot"],
    "C": ["Deck at 2.8 m on a battered round concrete drum, coping band on top",
          "Ammunition room inside: steel door at the back",
          "Steel stair up the side to a landing, steel railing round the rim",
          "Most 'permanent' look; compact footprint (13 m)"],
    "D": ["Two terraces: sandbag-faced earth terrace at 1.5 m, pit step at 3.0 m",
          "Crew shelter (timber + bags) and ready ammo on the lower terrace",
          "Wide plank steps from the ground, narrow steps up to the pit",
          "Highest gun; widest structure (17 x 18 m)"],
    "E": ["Deck at 3.2 m on a steel and timber scaffold, X-braced on all faces",
          "Plank deck with a 12-sided German sandbag parapet (no pit mesh)",
          "Camo fabric hung round three sides; timber stair + steel ladder at the back",
          "Light, 'field-improvised' look; open underneath"],
    "F": ["Deck at 2.8 m on one concrete column with a flared, ribbed head",
          "Ground round the column stays free: sandbag crew ring underneath",
          "Caged steel ladder braced to the column",
          "Smallest ground footprint: trenches can pass close by"],
}
COMMON = ("All: the game's own SM_GerPit_Pak + Pak 40 crew Blueprint; M_GerCamoConcretePalet_Atlas (concrete, planks, "
          "fabric), M_FieldTrench_Bank, M_TrenchPosition_Steel, German SM_Sandbags. No new shaders or textures. "
          "Violet line = line of fire helper only.")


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


SIDE_CROP = (0, 330, 1920, 750)


def sheet(did):
    spec = json.load(open(SCENES + did + ".json"))
    W, H = 2560, 1600
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, W, 96), fill=(32, 30, 30))
    d.rectangle((0, 92, W, 96), fill=RED)
    d.text((30, 18), "%s  %s" % (did, spec["title"]), font=F(54, True), fill=FG)
    d.text((760, 34), "Raised German Pak 40 pit - fires over trenches and Panzerschreck pits - concept " + ("v02" if "v02" in OUT else "v01"),
           font=F(28), fill=DIM)
    im.paste(fit(SHOTS + did + "_rts.png", 1600, 900), (30, 120))
    label(d, (44, 134), "RTS camera")
    for i, (v, t) in enumerate((("access", "Access (back)"), ("enemy", "Enemy side"))):
        y = 120 + i * 455
        im.paste(fit(SHOTS + "%s_%s.png" % (did, v), 870, 440, (0, 120, 1920, 1080)), (1660, y))
        label(d, (1672, y + 10), t)
    im.paste(fit(SHOTS + did + "_side.png", 870, 190, SIDE_CROP), (1660, 1030))
    label(d, (1672, 1040), "Side: line of fire over the Panzerschreck pit and trench", 22)
    y = 1050
    for line in NOTES[did]:
        d.text((40, y), line, font=F(32), fill=FG)
        y += 48
    cut = COMMON.rfind(" ", 0, 140)
    d.text((40, H - 110), COMMON[:cut], font=F(22), fill=DIM)
    d.text((40, H - 78), COMMON[cut + 1:], font=F(22), fill=DIM)
    name = OUT + "%s_%s_sheet.png" % (did, spec["title"])
    im.save(name)
    return spec["title"]


def overview(titles):
    W, H = 2560, 1720
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    d.text((30, 18), "Raised German Pak 40 pit - 6 concepts (pick one)", font=F(52, True), fill=FG)
    d.text((30, 84), "The game's Pak 40 pit lifted 2.4 to 3.2 m so it fires over field trenches and Panzerschreck "
                     "positions; rendered in Unreal with existing materials only", font=F(28), fill=DIM)
    for k, did in enumerate("ABCDEF"):
        x, y = 30 + (k % 3) * 845, 140 + (k // 3) * 790
        im.paste(fit(SHOTS + did + "_rts.png", 820, 461), (x, y))
        im.paste(fit(SHOTS + did + "_access.png", 405, 228, (0, 120, 1920, 1080)), (x, y + 466))
        im.paste(fit(SHOTS + did + "_side.png", 410, 228, (300, 300, 1700, 760)), (x + 410, y + 466))
        label(d, (x + 12, y + 12), "%s  %s" % (did, titles[did]))
    im.save(OUT + "GerPakRaised_concepts_v01.png")


NOTES["C1"] = ["C with feet: the 2.8 m concrete drum braced by 5 radial concrete slab feet",
               "Each foot: a sloped slab fin from the drum face out 3 m, on a flat footing pad",
               "Caged steel ladder flat against the back (between two feet) replaces the stair",
               "Ammunition room door moved to the right-back, between two feet; railing gap at the ladder"]
NOTES["C2"] = ["C on slab legs: a 1.2 m concrete drum head carried 2.8 m up on 5 concrete slab legs",
               "Each leg: a radial slab wall on a footing pad; open underneath",
               "The space under the head shelters crew and ammunition (crates shown)",
               "Caged steel ladder at the back between two legs; railing gap at the ladder"]


def overview_v02(titles):
    W, H = 2560, 900
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    d.text((30, 18), "Raised Pak 40 pit C refined - concrete slab feet + compact ladder (v02)", font=F(48, True), fill=FG)
    d.text((30, 80), "Left: C from v01 (stair). Middle: C1, drum on 5 slab feet. Right: C2, drum head on 5 slab legs.",
           font=F(28), fill=DIM)
    for k, did in enumerate(("C", "C1", "C2")):
        x, y = 30 + k * 845, 140
        im.paste(fit(SHOTS + did + "_rts.png", 820, 461), (x, y))
        im.paste(fit(SHOTS + did + "_access.png", 820, 230, (400, 250, 1760, 630)), (x, y + 466))
        label(d, (x + 12, y + 12), "%s  %s" % (did, titles[did]))
    im.save(OUT + "GerPakRaised_C_refine_v02.png")


if sys.argv[1:] == ["v02"]:
    OUT = ROOT + "Concepts/v02/"
    os.makedirs(OUT, exist_ok=True)
    titles = {"C": "Betonsockel (v01)"}
    titles.update({did: sheet(did) for did in ("C1", "C2")})
    overview_v02(titles)
else:
    titles = {did: sheet(did) for did in "ABCDEF"}
    overview(titles)
print("sheets in", OUT)
