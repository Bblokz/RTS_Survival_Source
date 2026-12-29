"""Writes views.txt: first a tusk and a root in the live and in the trial material, then heaps that the growth itself made and dressed (the house of pd-devour's pics_house_l3.txt),
live beside trial at 9 and 25 m, the same view four times for flicker, and the coat that dries and crumbles when the nest dies."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "1 exec ShowFlag.PostProcessMaterial 0", "1 danger 1", "1 exec RTS.PurpleDevour.KeepNests",
     "2 nest Nest_Tower -9000 -10300 9000 150", "2 nest Nest_Arc 16200 -2700 9000 50", "3 view 16200 -2700 60 1200 -52 160 90"]
t = 60.0


def do(line, wait=0.0):
    global t
    L.append("%.1f %s" % (t, line)); t += wait


ROOT, TUSK = "16200 -2700 60 1200 -52 160 90", "17700 -2700 150 900 -40 160 90"
for _ in range(10):
    do(PY + "rest.py 2", .1)
do("spine 1 17700 -2700", 4)
do(PY + "wears.py")
for kind in ("live", "trial"):
    if kind == "trial":
        do(PY + "swap.py wet body", .5); do(PY + "pose.py RootCord BeatGlow=0", .5)
        for _ in range(8):
            do(PY + "rest.py 2", .1)
    do("view " + ROOT, 2.2); do("shot root_" + kind, .4); do("view " + TUSK, 2.2); do("shot tusk_" + kind, .4)
do(PY + "wears.py")
# the approved coat and the cheaper one on the same house beside the Arc nest, then the ground of both
HOUSE = "13900 -4760 400 %d -45 160 90"
for w in (0, 1):
    for kind in ("", "cheap"):
        do("view " + HOUSE % 2500, .2); do(PY + "coat.py %shouse 13900 -4760 2500 %d" % (kind, w), .2)
        for _ in range(8 if w == 0 else 1):
            do(PY + "rest.py 2", .1)
        for dist in (1200, 2500, 4500, 7000):
            do("view " + HOUSE % dist, 2.2); do("shot wall%d_%d_%s" % (w, dist / 100, kind or "approved"), .3)
do(PY + "coat.py houseoff 13900 -4760 2500", .2)
for kind in ("wet", "cheap"):
    do(PY + "swap.py %s ground" % kind, .2)
    for _ in range(8):
        do(PY + "rest.py 2", .1)
    for dist in (1200, 3000, 6000):
        do("view 16200 -2700 60 %d -52 160 90" % dist, 2.2); do(PY + "swap.py %s ground" % kind, .1); do("shot ground_%d_%s" % (dist / 100, kind), .3)
# does the "normal moment" of the cost list look like one?
NORMAL = ("13900 -4760 6000", "14500 -4000 6000")
do("view 14900 -3600 60 5200 -52 160 90", .2)
do(PY + "coat.py cheaphouse %s 1 max=15" % NORMAL[0], .1); do(PY + "coat.py cheaprubble %s max=25" % NORMAL[1], .1)
for _ in range(8):
    do(PY + "rest.py 2", .1)
t += 1.5; do("shot normal_moment", .4)
do(PY + "coat.py houseoff %s max=15" % NORMAL[0], .1); do(PY + "coat.py rubbleoff %s max=25" % NORMAL[1], .1)
# one tank in the light, 60 % and 90 % of the clock, the live coat (approved) and the cheaper one
do("unit coated 1 -5800 -200 90 /Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C", .2)
do("view -5800 -200 100 1200 -45 0 90", 4)
for share in (6, 9):
    for kind in ("live", "cheap"):
        do(PY + "coat.py %sshare 0.%d 290 0 -5800 -200" % (kind, share), .2)
        for _ in range(8 if share == 6 else 1):
            do(PY + "rest.py 2", .1)
        for dist in (1200, 2500):
            do("view -5800 -200 100 %d -45 0 90" % dist, 2.2); do("shot tank%d_%d_%s" % (share, dist / 100, {"live": "approved"}.get(kind, kind)), .3)
assert t < 262, t
HEAPS = [("a", "-8521 -12484"), ("b", "-8442 -13968")]
t = 262.0
do("view %s 60 900 -45 180 90" % HEAPS[0][1], 1)
for kind in ("live", "trial", "cheap"):
    heap = "coat.py " + {"live": "heaplive", "trial": "heaptrial", "cheap": "cheapheaptrial"}[kind]
    do(PY + heap, .2)
    for _ in range(8):
        do(PY + "rest.py 2", .1)
    for name, at in HEAPS:
        for dist in (900, 2500):
            do("view %s 60 %d -45 180 90" % (at, dist), 2.2); do(PY + heap, .1); do("shot heap_%s%d_%s" % (name, dist / 100, kind), .3)
do("view %s 60 2500 -45 180 90" % HEAPS[0][1], 2.2)
for n in range(4):
    do(PY + "coat.py cheapheaptrial", .1); do("shot flick25_%d" % n, .4)
do("view %s 60 900 -45 180 90" % HEAPS[0][1], 2.2)
for n in range(4):
    do(PY + "coat.py cheapheaptrial", .1); do("shot flick9_%d" % n, .4)
do("view %s 60 1500 -48 180 90" % HEAPS[0][1], 2); start = t
do("kill Nest_Tower")
for after in (3, 6, 10, 14, 18, 22, 26, 30, 36, 46):
    t = start + after; do(PY + "coat.py cheapheaptrial", .1); do("shot dry_%02d" % after)
t += 1
do("report end", 1); do("quit")
open(R + "views.txt", "w").write("\n".join(L) + "\n"); print("%.0f s, %d pictures" % (t, sum(" shot " in l for l in L)))
