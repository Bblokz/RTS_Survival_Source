"""Writes views.txt for the pulse round: rubble bare and coated, one house at three weaknesses (two moments of the breath), the vein on the cords (three moments). 25 m and 50 m each."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "1.5 danger 1", "1.5 exec RTS.PurpleDevour.KeepNests",
     "2 nest Nest_Arc 16200 -2700 9000 50", "2 nest Nest_Tower -9000 -10300 9000 50", "3 exec ShowFlag.PostProcessMaterial 0"]
t = 60.0


def do(line, wait=0.0):
    global t
    L.append("%.1f %s" % (t, line)); t += wait


def look(name, view, wait=2.2):
    do("view " + view, wait); do("shot " + name, .4)


def rest(n):
    for _ in range(n):
        do(PY + "rest.py 2", .1)


HOUSE, HEAP, ARC = "-8363 -13181 400 %d -45 %d 90", "-9850 -13865 60 %d -58 %d 90", "16200 -2700 60 %d -52 160 90"
do("view " + HOUSE % (2500, 180), .5); rest(14)
for w, glow in ((0, .19), (.5, .19), (1, .19), (.5, .38), (1, .38)):
    do(PY + "coat.py house -8363 -13181 3500 %g 0 %g" % (w, glow), .1); rest(10 if w == 0 else 1)
    k = "house%d_%d_" % (w * 10, glow * 100)
    for name, dist in (("25", 2500), ("50", 5000)):
        look(k + "a" + name, HOUSE % (dist, 180)); t += 1.8; do("shot " + k + "a" + name + "_later", .4)
    look(k + "b25", HOUSE % (2500, 0))
do(PY + "coat.py house -8363 -13181 3500 0 1", .3); look("house_dry", HOUSE % (2500, 180))
do(PY + "coat.py houseoff -8363 -13181 3500", .1)
for kind in ("live", ""):
    do(PY + "coat.py rubble%s -8363 -13181 6000" % kind, .1); rest(8)
    for dist in (900, 2500):
        look("rubble%s_%d" % (kind or "trial", dist / 100), HEAP % (dist, 180))
    look("rubble%s_9b" % (kind or "trial"), HEAP % (900, 0))
# flicker: the same view several times
for dist in (2500, 5000):
    do("view " + HEAP % (dist, 180), 2.5)
    for n in range(4):
        do("shot flick%d_%d" % (dist / 100, n), .5)
# the nest dies: the coat dries and crumbles away before the field forgets the cells
do("view " + HEAP % (1200, 180), 2); do("shot dying_00", .1); do("kill Nest_Tower"); start = t
for after in (6, 10, 14, 18, 22, 28, 36, 46):
    t = start + after; do("shot dying_%02d" % after)
t += 1
do("report end", 1); do("quit")
open(R + "views.txt", "w").write("\n".join(L) + "\n"); print("%.0f s, %d pictures" % (t, sum(" shot " in l for l in L)))
