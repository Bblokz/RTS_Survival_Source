"""Writes views_veins.txt: today's light and the chosen one (B2 = Violet dusk with the calmer sun, B while there is no B2), live beside new (Tests/LookVeins). Camera looks along yaw -90 as in a match, so the low sun of B shines towards it.
Ground in the low sun and in the shade, the nest, a coated tank, rubble, the veins of a wall that is about to fall; for the ground also other strengths of the low-sun rule."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
PULSE = 6.2831853 / 1.396
WALL = "13900 -4760 400 %d -45 160 90"
GROUND = (("nest49", "16000 -1950 60 4873 -52 -90 90"), ("shade14", "15800 -700 450 1400 -50 -90 90"), ("fire16", "19600 -2400 100 1600 -50 -90 90"), ("sun20", "14900 -1500 300 2000 -52 -90 90"), ("sun35", "18500 -5200 60 3500 -52 -90 90"), ("body14", "16200 -2700 200 1400 -45 -90 90"), ("film", "14312 2773 200 7504 -46 -36 90"), ("sun60", "17500 -4500 60 6000 -52 -90 90"))
# other strengths of the low-sun rule
MORE = (("shine08", dict(DuskShine=.75)), ("shine12", dict(DuskShine=1.25)))
BASE = dict(DuskShine=1, DuskGlint=1)
NEWLIGHT = "dusk"          # light.py picks the design when the game runs
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "1 danger 1", "1 exec RTS.PurpleDevour.KeepNests", "1 exec RTS.PurpleDevour.KeepVehicles", "2 nest Nest_Arc 16200 -2700 9000 50", "40 unit coated 1 -5800 -200 90 " + TANK, "56 unit plain 1 18200 -4900 60 " + TANK]
t = 60.0


def do(line, wait=0.0):
    global t
    L.append("%.2f %s" % (t, line)); t += wait


def rest(n):
    for _ in range(n):
        do(PY + "rest.py 2", .1)


def look(kind):
    do(PY + "swap.py %s ground detail body" % kind, .3); do(PY + "coat.py %srubble 16200 -2700 6000" % {"live": "cheap"}.get(kind, kind), .3)


def walls(design):
    """The same moment of the pulse for every kind. Early in the run: later the growth eats this house."""
    global t
    do("view " + WALL % 1200, .2)
    for kind in ("cheap", "veins"):          # for the shaders
        do(PY + "coat.py %shouse 13900 -4760 2500 1" % kind, .2); rest(8)
    start = t + 1
    for turn, (kind, weak, name) in enumerate((("cheap", 1, "live"), ("veins", 1, "new"), ("veins", .4, "new04"))):
        t = start + turn * 2 * PULSE
        do(PY + "coat.py %shouse 13900 -4760 2500 %g" % (kind, weak), .1)
        for dist in (1200, 2500, 4500):
            do("view " + WALL % dist, 1.6); do("shot %s_wall%d_%s" % (design, dist / 100, name), .3)
        do("view 13900 -4760 400 3000 -52 -90 90", 1.6); do("shot %s_match30_%s" % (design, name), .3)
    do(PY + "coat.py houseoff 13900 -4760 2500 1", .2)


def ground(design, views):
    global t
    for kind, name in (("live", "live"), ("veins", "new")):
        look(kind)
        for n, (view, pose) in enumerate(views):
            do("view " + pose, .2); rest(8 if n == 0 else 3); t += 2; do("shot %s_%s_%s" % (design, view, name), .3)


def tank(design):
    global t
    for kind, name in (("live", "live"), ("veins", "new")):
        do("view -5800 -200 100 1500 -48 -90 90", .3); do(PY + "coat.py %sshare 0.9 290 0 -5800 -200" % kind, .3); rest(5); t += 2; do("shot %s_tank15_%s" % (design, name), .3)


def tusk(design):
    """A tusk that is out: live, then with the trial's skin. A spine is out 2 to 4 s after the order."""
    global t
    for kind, name in (("live", "live"), ("veins", "new")):
        for n in range(2):          # the first time only prepares the shaders
            do("view 17700 -2700 150 1300 -45 -90 90", .1); do("spine 1 17700 -2700", 2.4); do(PY + "swap.py %s body" % kind, .4)
            if n:
                do("shot %s_tusk13_%s" % (design, name), .3)
            else:
                rest(4)
            t += 13


ALL = "coat.py %shouse 16200 -2700 9000 0.3"          # every wall in the cover, as the whole street looks after the save
import sys
if "all" in sys.argv:
    do("view " + GROUND[0][1], .2); do(PY + "light.py today", 1)
    walls("today"); ground("today", GROUND[:2] + GROUND[3:4]); tank("today")
do(PY + "light.py " + NEWLIGHT, 6)
if "short" not in sys.argv:
    walls(NEWLIGHT)
for kind, name in (("live", "live"), ("veins", "new")):
    look(kind); do(PY + ALL % {"live": "cheap"}.get(kind, kind), .3)
    for n, (view, pose) in enumerate(GROUND):
        do("view " + pose, .2); rest(8 if n == 0 else 3); t += 2; do("shot %s_%s_%s" % (NEWLIGHT, view, name), .3)
for name, values in MORE:
    for k, v in dict(BASE, **values).items():
        do("param %s %g" % (k, v))
    for view in ("shade14", "sun20", "nest49"):
        do("view " + dict(GROUND)[view], 2.4); do("shot %s_%s_%s" % (NEWLIGHT, view, name), .3)
if "all" in sys.argv:
    for k, v in BASE.items():
        do("param %s %g" % (k, v))
    tank(NEWLIGHT); tusk(NEWLIGHT)
do("quit")
open(R + "views_veins.txt", "w", newline="\n").write("\n".join(L) + "\n"); print("%.0f s, %d pictures" % (t, sum(" shot " in a for a in L)))
