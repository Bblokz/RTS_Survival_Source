"""Writes views_dusk.txt: only the chosen dusk light, everything live, then everything new (ground, organisms, walls, rubble) BEFORE any picture of it, so that no picture mixes both.
Camera as in a match (yaw -90) and two views from the opposite side; a coated and a plain tank, rubble; at the end other strengths of the ground."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
V = (("match30", "13900 -4760 400 3000 -52 -90 90"), ("match30opp", "13900 -4760 400 3000 -52 90 90"), ("sun20", "14900 -1500 300 2000 -52 -90 90"), ("sun35", "18500 -5200 60 3500 -52 -90 90"), ("sun35opp", "18500 -5200 60 3500 -52 90 90"),
     ("shade14", "15800 -700 450 1400 -50 -90 90"), ("rubble16", "19600 -2400 100 1600 -50 -90 90"), ("nest49", "16000 -1950 60 4873 -52 -90 90"), ("film", "14312 2773 200 7504 -46 -36 90"))
BASE = dict(DuskShine=1, DuskGlint=1, DuskRed=.29)
MORE = (("shine08", dict(DuskShine=.8)), ("glint2", dict(DuskGlint=2)))
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "1 danger 1", "1 exec RTS.PurpleDevour.KeepNests", "1 exec RTS.PurpleDevour.KeepVehicles", "2 nest Nest_Arc 16200 -2700 9000 50", "40 unit coated 1 -5800 -200 90 " + TANK]
t = 60.0


def do(line, wait=0.0):
    global t
    L.append("%.2f %s" % (t, line)); t += wait


def rest(n):
    for _ in range(n):
        do(PY + "rest.py 2", .1)


def dress(kind):
    do(PY + "swap.py %s ground detail body" % kind, .3); kind = {"live": "cheap"}.get(kind, kind)
    do(PY + "coat.py %srubble 16200 -2700 6000" % kind, .3); do(PY + "coat.py %shouse 16200 -2700 9000 0.6" % kind, .3); do(PY + "coat.py %sshare 0.9 290 0 -5800 -200" % kind, .3)


do("view " + V[0][1], .2); do(PY + "light.py dusk", 6);
for kind, name in (("live", "live"), ("veins", "new")):
    dress(kind)
    for n, (view, pose) in enumerate(V + (("tank15", "-5800 -200 100 1500 -48 -90 90"),)):
        do("view " + pose, .2); rest(8 if n == 0 else 3); t += 1.6; do("shot %s_%s" % (view, name), .3)
for name, values in MORE:
    for k, v in dict(BASE, **values).items():
        do("param %s %g" % (k, v))
    for view in ("match30", "sun20", "shade14"):
        do("view " + dict(V)[view], 2.0); do("shot %s_%s" % (view, name), .3)
for k, v in BASE.items():
    do("param %s %g" % (k, v))
# last, because this tank fights and tears holes into the cover
do("view 14600 -2300 300 1500 -50 -90 90", .2); do("unit plain 1 14600 -2300 60 " + TANK, 3.5); do("shot plain12_new", .3); dress("live"); do("view 14600 -2300 300 1500 -50 -90 90", 1.6); do("shot plain12_live", .3)
do("quit")
open(R + "views_dusk.txt", "w", newline="\n").write("\n".join(L) + "\n"); print("%.0f s, %d pictures" % (t, sum(" shot " in a for a in L)))
