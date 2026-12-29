"""Writes views.txt: old and wet look from the same cameras, variants of the numbers, coats, and the drawing cost, all in one run."""
import json, sys
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3",
     "2 nest Nest_Arc 16200 -2700 9000 50", "2 nest Nest_Invalides -16200 1600 9000 50", "2 nest Nest_Tower -9000 -10300 9000 50",
     "2 artery Artery_Arc 4017 -3983 16200 -2700 12500 -2400 10200 -3200 4700 -3900 600 -4400 -4300 -5000 -8300 -5000",
     "2 artery Artery_Invalides -13497 -3403 -16200 1600 -14300 -2600 -12200 -4700 -8300 -5000", "2 artery Artery_Tower -8650 -7650 -9000 -10300 -8300 -5000",
     "3 exec ShowFlag.PostProcessMaterial 0", "60 heart Heart -8300 -5000 11000 2000 15000 40", "64 vulnerable Heart 1",
     "66 unit squad 1 11000 -1500 0 /Game/RTS_Survival/Blueprints/Squads/Ger/ArmoryUnlocked/Squad_Ger_HazmatVultures.Squad_Ger_HazmatVultures_C",
     "66 unit tank 1 10800 -2600 200 /Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"]
t = 72.0


def do(line, wait=0.0):
    global t
    L.append("%.1f %s" % (t, line)); t += wait


TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"


def views(tag, table):
    for n, v in table:
        do("view " + v, 2.2); do("shot %s_%s" % (tag, n), 0.4)


FRONT = [("front20", "10300 -2100 40 2000 -52 20 90"), ("front35", "10600 -2100 40 3500 -55 20 90"), ("front60", "11500 -2100 40 6000 -60 20 90")]
MID = [("nest30", "16200 -2700 60 3000 -52 160 90"), ("units20", "10900 -2000 60 2000 -52 60 90"), ("sun35", "12500 -1200 40 3500 -58 0 90"),
       ("heart35", "-8300 -5000 60 3500 -65 0 90"), ("shade30", "-5900 -2400 60 2600 -52 0 90"), ("artery25", "600 -4400 60 2500 -52 60 90"),
       ("wide60", "11500 -1700 60 5800 -55 0 90")]
VARIANTS = json.load(open(R + "variants.json"))


def swap(look, parts="", wait=3.0):
    do((PY + "swap.py %s %s" % (look, parts)).strip(), wait)


# the editor compiles a material when it is first seen: show the wet one and stand still until that is over
do("view 11500 -1700 60 5800 -55 0 90")
swap("wet", wait=.5)
for i in range(16):
    do(PY + "rest.py 2", .1)
do("view 10600 -2100 40 3500 -55 20 90", .5)
for m in ("wet", "old"):
    swap(m); views(m, FRONT)
views("old", MID)
# what the owner's game shows now: the live wet ground and pieces, with the old bodies
swap("live", "ground detail", .5)
for i in range(6):
    do(PY + "rest.py 2", .1)
views("now", MID)
swap("wet"); views("wet", MID)
# hits on a nest (pd-spines): clench of the body, a shielding cord, the crest of its swelling; the artery stands in for a root cord
do("view 16200 -2700 60 1500 -50 160 90", 1.5)
for n, a in (("clench0", "Morph=0"), ("clench25", "Morph=0.25"), ("clench50", "Morph=0.5"), ("flare", "Morph=0.25 GlowStrength=4")):
    do(PY + "pose.py SM_PD_NestBody " + a, 1); do("shot wet_" + n, .4)
do(PY + "pose.py SM_PD_NestBody Morph=0 GlowStrength=1")
do("view 600 -4400 60 1500 -50 60 90", 1.5)
for n, a in (("cord1", "SwellAmount=9 GlowStrength=1"), ("cordshield", "SwellAmount=13.5 GlowStrength=1.6"), ("cordcrest", "SwellAmount=31 GlowStrength=4.1")):
    do(PY + "pose.py ArterySegment " + a, 1); do("shot wet_" + n, .4)
do(PY + "pose.py ArterySegment SwellAmount=9 GlowStrength=1")
now = {}
for name, values in VARIANTS.items():
    if name == "base":
        now = dict(values); continue
    for k, v in values.items():
        do("param %s %g" % (k, v))
    t += .3
    views("var" + name, [MID[3], MID[4], MID[6]])
    for k in values:
        do("param %s %g" % (k, now[k]))
# three tanks in the light, coated as the clock of the game does it at 0.3, 0.6 and 0.9
PLACES = [(-900, .3), (-200, .6), (500, .9)]
for y, share in PLACES:
    do("unit coated%d 1 -5800 %d 90 %s" % (share * 10, y, TANK), 1)
do("view -5800 -200 100 2100 -45 0 90", 2)
for y, share in PLACES:
    do(PY + "coat.py share %g 290 0 -5800 %d" % (share, y), .1)
do(PY + "coat.py walls -9476 -13400 2600 1000 1 0", .1)
for i in range(20):
    do(PY + "rest.py 2", .1)
do("shot wet_tanks", .4)
do("view -5800 -900 100 1100 -40 0 90", 1.5); do("shot wet_tank3", .4)
do("view -5800 -200 100 1100 -40 0 90", 1.5); do("shot wet_tank6", .4)
do("view -5800 500 100 1100 -40 0 90", 1.5); do("shot wet_tank9", .4)
do("view -9476 -12900 300 3000 -48 -90 90", 4); do("shot wet_wall0", .4)
do("view -9476 -13800 300 3500 -48 0 90", 2.5); do("shot wet_wall1", .4)
do("view -8700 -12600 300 1500 -30 -90 90", 2)
for n, a in (("none", "600 0 0"), ("half", "600 1 0"), ("full", "2500 1 0"), ("thin", "1000 0.35 0"), ("dry", "1000 1 1")):
    do(PY + "coat.py walls -9476 -13400 2600 %s" % a, 2); do("shot wet_coat_" + n, .4)
# cost at the widest view
do("view 11500 -1700 60 5800 -55 0 90", 2)


def cost(name, profile=False):
    do("measure %s 200" % name, 7.5)
    if profile:
        do("exec ProfileGPU", 1)


swap("old"); cost("old1", True)
swap("live", "ground detail"); cost("now_game", True); swap("old", "ground detail", 1)
swap("wet", "detail"); cost("detail"); swap("old", "detail", 1)
swap("wet", "body"); cost("body", True); swap("old", "body", 1)
swap("wet", "ground"); cost("ground", True)
for n, k, v, back in (("ground_cut10", "Cut", .1, .3), ("ground_no_mirror", "RoughWet", .45, .22)):
    do("param %s %g" % (k, v), .5); cost(n); do("param %s %g" % (k, back))
swap("wet"); cost("wet1", True)
do("hide 1", 1); cost("none", True); do("hide 0", 1)
swap("old"); cost("old2"); swap("wet"); cost("wet2")
do("report end", 1); do("quit")
open(R + "views.txt", "w").write("\n".join(L) + "\n"); print("%.0f s, %d pictures" % (t, sum(" shot " in l for l in L)))
