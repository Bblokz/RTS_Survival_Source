"""Writes views.txt for the last round. First what the game's own code shows after a fresh load (no material is swapped), then the trial of the cord pulse and
the early vehicle coat from Tests/Look. job.sh plays it with the wet bodies switched on for that run only."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "1.5 danger 1", "1.5 exec RTS.PurpleDevour.KeepNests",
     "2 nest Nest_Arc 16200 -2700 9000 50", "2 nest Nest_Tower -9000 -10300 9000 150",
     "2 artery Artery_Arc 4017 -3983 16200 -2700 12500 -2400 10200 -3200 4700 -3900 600 -4400 -4300 -5000 -8300 -5000", "3 exec ShowFlag.PostProcessMaterial 0",
     "50 heart Heart -8300 -5000 11000 2000 15000 40", "70 unit tank 1 10800 -2300 200 " + TANK]
t = 60.0


def do(line, wait=0.0):
    global t
    L.append("%.1f %s" % (t, line)); t += wait


def look(name, view, wait=2.2):
    do("view " + view, wait); do("shot " + name, .4)


def rest(n):
    for _ in range(n):
        do(PY + "rest.py 2", .1)


do("view 11366 -2748 40 3500 -50 20 90", .5); rest(16)
t = max(t, 76)
do(PY + "wears.py")
look("game_front35", "11366 -2748 40 3500 -50 20 90"); look("game_front20", "11366 -2748 40 2000 -45 20 90"); look("game_front20b", "11366 -2748 40 2000 -45 200 90")
look("game_front60", "11366 -2748 40 6000 -55 20 90")
# one house beside the Tower nest: as the live coat wraps it, then the trial at three weaknesses, two moments of the beat each
A, B, FAR = "-8363 -13181 500 4200 -42 180 90", "-8363 -13181 500 4200 -42 0 90", "-8363 -13181 300 6000 -52 180 90"
t = max(t, 88)
look("house_now_a", A); look("house_now_b", B); look("house_now_far", FAR)
do(PY + "coat.py house -8363 -13181 3500 0", .1); rest(14)
do(PY + "coat.py rubble -8363 -13181 6000", .1); rest(8)
look("house_w0_a", A); look("house_w0_b", B); look("house_w0_far", FAR)
for w in (.5, 1):
    do(PY + "coat.py house -8363 -13181 3500 %g" % w, .3)
    look("house_w%d_a0" % (w * 10), A); t += .8; do("shot house_w%d_a1" % (w * 10), .4)
    look("house_w%d_b" % (w * 10), B); look("house_w%d_far" % (w * 10), FAR)
do(PY + "coat.py house -8363 -13181 3500 0 1", .3); look("house_dry_b", B)
do(PY + "coat.py house -8363 -13181 3500 1", .1)
look("game_nest30", "16200 -2700 60 3000 -52 160 90"); look("game_nest15", "16200 -2700 60 1500 -48 160 90")
look("game_heart35", "-8300 -5000 60 3500 -65 0 90"); look("game_shade30", "-5900 -2400 60 2600 -52 0 90"); look("game_wide60", "11500 -1700 60 5800 -55 0 90")
look("game_artery25", "600 -4400 60 2500 -52 60 90")
# the trial: cords with the pulse; the state of the cords (GlowStrength 1.6 = shields) comes from the game
do("view 16200 -2700 60 3000 -52 160 90"); do(PY + "swap.py wet body", 1); rest(10)
for glow in (1.5, 3, 5):
    do(PY + "pose.py RootCord BeatGlow=%g" % glow); do(PY + "pose.py RootKnot BeatGlow=%g" % glow, 1)
    for phase in range(3):
        do("shot cord%g_30_%d" % (glow, phase), .6)
do("view 16200 -2700 60 1500 -48 160 90", 2); do("shot film5_15", .4)
for part in ("RootCord", "Artery", "NestBody"):
    do(PY + "pose.py %s FilmTiling=1.5" % part)
do("exec r.VSync 0", 1); do("shot film15_15", .4); do("view 600 -4400 60 1500 -50 60 90", 2.2); do("shot film15_artery", .4)
do(PY + "pose.py Artery FilmTiling=5", .8); do("shot film5_artery", .4)
for part in ("RootCord", "NestBody"):
    do(PY + "pose.py %s FilmTiling=5" % part)
do(PY + "pose.py RootCord BeatGlow=3 GlowStrength=1"); do(PY + "pose.py RootKnot BeatGlow=3 GlowStrength=1", 1); do("shot cordcut_30", .4)
do("view 16200 -2700 60 1500 -48 160 90", 2); do("shot cordcut_15", .4)
do(PY + "pose.py RootCord GlowStrength=1.6"); do(PY + "pose.py RootKnot GlowStrength=1.6", 1)
for phase in range(3):
    do("shot cord3_15_%d" % phase, .6)
do("view 16200 -2700 60 3000 -52 340 90", 2.2); do("shot cord3_other", .4)
# tanks beside the cover's reach, coated as the clock does it
PLACES = [(-900, .1), (-200, .3), (500, .6)]
for y, share in PLACES:
    do("unit coated%d 1 -5800 %d 90 %s" % (share * 10, y, TANK), 1)
do("view -5800 -200 100 2100 -45 0 90", 1)
for y, share in PLACES:
    do(PY + "coat.py share %g 290 0 -5800 %d" % (share, y), .1)
rest(12)
do("shot tanks20", .4)
do("view -5800 -200 100 3000 -52 0 90", 1.5); do("shot tanks30", .4)
for y, share in PLACES:
    do("view -5800 %d 100 1100 -40 0 90" % y, 1.2); do("shot tank%d" % (share * 10), .4)
# heaps of the eaten house and of the map
do(PY + "coat.py rubble -8363 -13181 6000", .1); rest(8)
for name, view in (("heap_b", B), ("heap_a", A), ("heap_near", "-8363 -13181 100 2200 -45 0 90"), ("heap_far", FAR)):
    look(name, view)
do(PY + "wears.py"); do("report end", 1); do("quit")
open(R + "views.txt", "w").write("\n".join(L) + "\n"); print("%.0f s, %d pictures" % (t, sum(" shot " in l for l in L)))

# ---- second game: the cost at the widest view, without danger, so that only the swapped materials differ
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "2 nest Nest_Arc 16200 -2700 9000 50", "2 nest Nest_Invalides -16200 1600 9000 50", "2 nest Nest_Tower -9000 -10300 9000 50",
     "2 artery Artery_Arc 4017 -3983 16200 -2700 12500 -2400 10200 -3200 4700 -3900 600 -4400 -4300 -5000 -8300 -5000", "3 exec ShowFlag.PostProcessMaterial 0", "60 heart Heart -8300 -5000 11000 2000 15000 40"]
t = 90.0
WIDE = "11500 -1700 14000"
do("view 11500 -1700 60 5800 -55 0 90", 1)


def swap(which):
    do(PY + "swap.py " + which, 1)


swap("wet"); do(PY + "coat.py house %s 1" % WIDE, .1); do(PY + "coat.py rubble %s" % WIDE, .1); rest(16); do("shot cost_wrapped", .4)
# name, look of the growth, houses wrapped, rubble coated
for name, look_, house, rubble in (("old1", "old", 0, 0), ("wet1", "wet", 0, 0), ("wet_rubble1", "wet", 0, 1), ("wet_house1", "wet", 1, 0), ("wet_all1", "wet", 1, 1),
                                   ("old2", "old", 0, 0), ("wet2", "wet", 0, 0), ("wet_rubble2", "wet", 0, 1), ("wet_house2", "wet", 1, 0), ("wet_all2", "wet", 1, 1)):
    swap(look_); do(PY + ("coat.py house %s 1" if house else "coat.py houseoff %s") % WIDE, .5); do(PY + ("coat.py rubble %s" if rubble else "coat.py rubbleoff %s") % WIDE, 3)
    do("measure %s 200" % name, 7.5)
do("quit")
open(R + "views2.txt", "w").write("\n".join(L) + "\n"); print("%.0f s" % t)
