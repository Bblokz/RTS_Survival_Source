"""Compose the wall platform concept sheets from wp_render.py shots. python wp_sheets.py"""
import json
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/"
SHOTS, SCENES, OUT = ROOT + "shots/", ROOT + "scenes/", ROOT + "Concepts/v01/"
os.makedirs(OUT, exist_ok=True)
F = lambda s, b=False: ImageFont.truetype("C:/Windows/Fonts/" + ("arialbd.ttf" if b else "arial.ttf"), s)
BG, FG, DIM, RED = (22, 22, 24), (235, 232, 226), (165, 160, 152), (196, 46, 40)
NOTES = {
    "A": ["Flat camo slab across the wall on six concrete corbels (3 per face)",
          "53-K behind a concrete parapet with a low embrasure, two Soviet emblems",
          "2 DShKs on concrete pedestals in sandbag rings at the front corners",
          "120 mm mortar in a sandbag ring at the back, ammo crates",
          "Ladder: flat on the inner wall face through a deck hatch, safety cage,",
          "  stand-off brackets with X bracing every 1.5 m, concrete foot"],
    "B": ["Stepped: lower deck plus a raised battered gun block (+2 m) with steps",
          "53-K on the raised block behind a sandbag row: fires over the wall walk",
          "AA tower at one end (+4 m) with 2 DShKs; 3rd DShK on the lower deck",
          "120 mm mortar ring on the lower deck",
          "Ladder: in a concrete shaft (two cheeks + lintel) on the inner face,",
          "  rust tie bands across the open side, hazard-striped lintel"],
    "C": ["Casemate straddling the wall: battered front, roof slab, open rear yard",
          "53-K under the roof, firing through a low embrasure (best protected)",
          "2 DShKs in sandbag rings on the roof (AA), roof ladder from the yard,",
          "  3rd DShK and the 120 mm mortar in the yard",
          "Ladder: steep braced ship ladder (stringers, treads, hand rails),",
          "  red mid trestle with X braces, two concrete foot blocks"],
    "D": ["Three round camo drums on mushroom corbels, linked by walk slabs",
          "Left drum: DShK pair; centre (largest): 53-K; right: 120 mm mortar",
          "Hazard band round each drum floor, sandbags on the drum parapets",
          "Reads as three separate gun positions from the RTS camera",
          "Ladder: switchback, two caged flights and a steel landing at 4 m",
          "  on a concrete post, rust struts back to the wall"],
    "E": ["Bridge deck carried by the wall AND two heavy piers inside the base",
          "53-K at the wall edge behind tall sandbag walls (gap for the gun)",
          "Raised concrete nest at the back: 3 DShKs in a row firing over the gun",
          "120 mm mortar ring on the deck; covered space under the deck",
          "Ladder: inside the hollow pier (door at the foot, hatch with rail",
          "  at the top): the pier itself is the reinforcement"],
}
COMMON = "All: MI_SovietConcrete camo, M_ZoneIndustry_Atlas2 steel + hazard, M_Nuclear_Tower_Soviet red/rust, " \
         "MI_Emblem_DirectorOfShield, MI_Rus_SandBag_01 bags. No new shaders."


def fit(path, w, h):
    return Image.open(path).convert("RGB").resize((w, h), Image.LANCZOS)


def label(d, xy, text):
    x, y = xy
    tw = d.textlength(text, font=F(26, True))
    d.rectangle((x, y, x + tw + 24, y + 40), fill=(0, 0, 0))
    d.text((x + 12, y + 6), text, font=F(26, True), fill=FG)


def sheet(did):
    spec = json.load(open(SCENES + did + ".json"))
    W, H = 2560, 1640
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, W, 96), fill=(32, 30, 30))
    d.rectangle((0, 92, W, 96), fill=RED)
    d.text((30, 18), "%s  %s" % (did, spec["title"]), font=F(54, True), fill=FG)
    d.text((620, 34), "Soviet wall weapon platform - 53-K 45 mm, 120 mm mortar, DShK set - concept v01",
           font=F(28), fill=DIM)
    big = fit(SHOTS + did + "_rts.png", 1600, 900)
    im.paste(big, (30, 120))
    label(d, (44, 134), "RTS camera (inside the base)")
    for i, (v, t) in enumerate((("front", "Enemy side"), ("ladder", "Ladder (inner face)"), ("deck", "Deck"))):
        y = 120 + i * 305
        im.paste(fit(SHOTS + "%s_%s.png" % (did, v), 870, 490).resize((870, 290)) if False else
                 fit(SHOTS + "%s_%s.png" % (did, v), 520, 292), (1660, y))
        label(d, (1672, y + 10), t)
    # notes, bottom left; ladder close-up bottom right
    y = 1050
    for line in NOTES[did]:
        d.text((40, y), line, font=F(32), fill=FG)
        y += 46
    d.text((40, H - 60), COMMON, font=F(22), fill=DIM)
    im.paste(fit(SHOTS + did + "_ladder.png", 870, 490), (1660, 1060))
    label(d, (1672, 1070), "Ladder close")
    # front close at right of top column already; right column x 2200
    for i, v in enumerate(("front", "deck")):
        pass
    im.save(OUT + "%s_%s_sheet.png" % (did, spec["title"].replace("-", "")))
    return spec["title"]


def overview(titles):
    W, H = 2560, 1500
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    d.text((30, 18), "Soviet wall weapon platform - 5 concepts (pick one)", font=F(52, True), fill=FG)
    d.text((30, 84), "53-K 45 mm AT gun + 120 mm mortar + DShK set on a Rus_Building_Wall_Soviet straight, "
                     "reinforced ladder down; rendered in Unreal with the game's own materials", font=F(28), fill=DIM)
    cells = [(30, 140), (880, 140), (1730, 140), (455, 820), (1305, 820)]
    for (x, y), did in zip(cells, "ABCDE"):
        im.paste(fit(SHOTS + did + "_rts.png", 800, 450), (x, y))
        im.paste(fit(SHOTS + did + "_front.png", 395, 222), (x, y + 455))
        im.paste(fit(SHOTS + did + "_ladder.png", 395, 222), (x + 405, y + 455))
        label(d, (x + 12, y + 12), "%s  %s" % (did, titles[did]))
    im.save(OUT + "WallPlatform_concepts_v01.png")


titles = {did: sheet(did) for did in "ABCDE"}
overview(titles)
print("sheets in", OUT)
