"""Writes views_cost.txt for the quiet batch: what the saved look costs in the saved light of Coop_Paris, against Warsaw's look without coats.
worst = everything in view wrapped; normal = one grown nest, 15 house pieces, all rubble dressed as the game does it. Three rounds each, in changing order.
old = old ground, pieces and bodies, no coats | ground = only the ground, pieces and bodies new | live = everything | noskirt = live, but bare skirts (the most a shorter skirt distance could save)
Limits of the coordinator: normal at most +0.5 ms, worst at most +0.7 ms."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", PY.join(["2 ", "fog_off.py"])]
L += ["2 nest Nest_%s 9000 50" % n for n in ("Arc 16200 -2700", "Invalides -16200 1600", "Tower -9000 -10300")]
L += ["2 artery Artery_Arc 4017 -3983 16200 -2700 12500 -2400 10200 -3200 4700 -3900 600 -4400 -4300 -5000 -8300 -5000", "60 heart Heart -8300 -5000 11000 2000 15000 40"]
LOOKS = {"old": ("old", "off"), "ground": ("live", "off"), "live": ("live", "on"), "noskirt": ("live", "noskirt")}
PLACES = (("worst", "11500 -1700 60 5800 -55 0 90", "11500 -1700 14000"), ("normal", "14900 -3600 60 5200 -52 160 90", "13900 -4760 6000 houses=15"))
ROUNDS = (("old", "live", "noskirt", "ground"), ("ground", "noskirt", "live", "old"), ("live", "old", "ground", "noskirt"))
t = 90.0


def do(line, wait=0.0):
    global t
    L.append("%.1f %s" % (t, line)); t += wait


def scene(look, houses):
    do(PY + "swap.py " + LOOKS[look][0], .5); do(PY + "cost_look.py coats %s %s" % (LOOKS[look][1], houses), .5)


for name, view, houses in PLACES:
    do("view " + view, 1)
    for look in ("old", "ground", "noskirt", "live"):          # everything drawn once first, so that no measure waits for a shader; the pictures prove what was measured
        scene(look, houses)
        for _ in range(12):
            do(PY + "rest.py 2", .1)
        t += 1.5; do("shot %s_%s" % (name, look), .4)
    for turn, looks in enumerate(ROUNDS, 1):
        for look in looks:
            scene(look, houses); t += 3; do("measure %s_%s%d 200" % (name, look, turn), 7.5)
    do(PY + "cost_look.py coats off 11500 -1700 14000", .5)
do("view -9314 -6760 20 3000 -55 270 80", 1); do("spine 1 -9314 -6714", 13); do(PY + "crack_cost.py make -9314 -6760 6", 1)          # light in the cracks: 36 slabs from the normal height
for look in ("plain", "light"):
    do(PY + "crack_cost.py " + look, .5)
    for _ in range(6):
        do(PY + "rest.py 2", .1)
    t += 1.5; do("shot cracks_" + look, .4)
for turn, looks in enumerate((("plain", "light"), ("light", "plain"), ("plain", "light")), 1):
    for look in looks:
        do(PY + "crack_cost.py " + look, 3); do("measure cracks_%s%d 200" % (look, turn), 7.5)
do("quit")
open(R + "views_cost.txt", "w", newline="\n").write("\n".join(L) + "\n")
print("%.0f s, %d measures" % (t, sum(" measure " in a for a in L)))
