"""Writes r9. views.txt: a tusk caught while it is out, live beside trial, and the weak house at the SAME moment of its pulse, approved beside cheap.
views2.txt: heaps of houses that the growth really ate (map, catalogue and times of pd-devour's pics_house_l3.txt), live, approved and cheap, then the drying."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
HEAD = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "1 exec ShowFlag.PostProcessMaterial 0", "1 danger 1", "1 exec RTS.PurpleDevour.KeepNests"]
L, t = [], 0.0


def do(line, wait=0.0):
    global t
    L.append("%.2f %s" % (t, line)); t += wait


def rest(n):
    for _ in range(n):
        do(PY + "rest.py 2", .1)


def write(name):
    do("quit"); open(R + name, "w", newline="\n").write("\n".join(L) + "\n"); print("%s %.0f s, %d pictures" % (name, t, sum(" shot " in a for a in L)))


L, t = HEAD + ["2 nest Nest_Arc 16200 -2700 9000 50", "3 view 17700 -2700 150 1100 -35 160 90"], 60.0
rest(8)
for kind in ("live", "trial"):
    if kind == "trial":
        do(PY + "swap.py wet body", .3); do(PY + "pose.py RootCord BeatGlow=0", .3)
    # once for the shaders, once for the pictures; it is out 2 to 4 s after the order
    do("spine 1 17700 -2700", 3); rest(5); t += 14
    do("spine 1 17700 -2700", 2.4)
    for n in range(4):
        do("shot tusk%d_%s" % (n, kind), .5)
    do(PY + "wears.py", 14)
PULSE = 6.2831853 / 1.396
HOUSE = "13900 -4760 400 %d -45 160 90"
start = t
for turn, kind in enumerate(("", "cheap", "", "cheap")):          # the first two only prepare the shaders
    t = start + turn * 3 * PULSE if turn < 2 else start + (turn * 3 + 3) * PULSE
    do("view " + HOUSE % 1200, .2); do(PY + "coat.py %shouse 13900 -4760 2500 1" % kind, .2)
    if turn < 2:
        rest(8); continue
    for dist in (1200, 2500, 4500):
        do("view " + HOUSE % dist, 2.6); do("shot wall1_%d_%s" % (dist / 100, kind or "approved"), .4)
write("views.txt")

HEAPS = "-8750 -13181 60 %d -42 180 90"
L, t = HEAD + ["2 nest Nest_Tower -9000 -10300 9000 150", "42 view -8363 -13181 500 4200 -42 180 90"], 262.0
for kind in ("live", "trial", "cheap"):
    dress = PY + "coat.py " + {"live": "heaplive", "trial": "heaptrial", "cheap": "cheapheaptrial"}[kind]
    do("view -8363 -13181 500 2200 -35 180 90", .2); do(dress, .2); rest(8); t += 1.5; do(dress, .1); do("shot heap_near_" + kind, .3)
    for dist in (900, 2500):
        do("view " + HEAPS % dist, 2.2); do(dress, .1); do("shot heap_a%d_%s" % (dist / 100, kind), .3)
# the white dust decal MARK_spill_0160, partly on a skirt: the live and the approved coat let it through, the cheap one must not
for kind in ("live", "trial", "cheap"):
    dress = PY + "coat.py " + {"live": "heaplive", "trial": "heaptrial", "cheap": "cheapheaptrial"}[kind]
    do("view -10208 -15191 45 2500 -45 180 90", 2.2); do(dress, .1); do("shot dust_" + kind, .3)
for dist in (2500, 900):
    do("view " + HEAPS % dist, 2.2); do(PY + "coat.py cheapheaptrial", .1)
    for n in range(4):
        do("shot flick%d_%d" % (dist / 100, n), .4)
do("view " + HEAPS % 2500, 1)
do("kill Nest_Tower"); start = t
for after in (10, 22, 28, 32, 36, 40, 44, 48, 52, 56, 60, 66):
    t = start + after; do(PY + "coat.py cheapheaptrial", .1); do("shot dry_%02d" % after)
t += 1
write("views2.txt")
open(R + "views2.args", "w", newline="\n").write("/Game/RTS_Survival/Maps/UnitTests/UT_CoopParis\n-RTSRuinFallCatalog=/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Sections/DA_ParisRuinCatalog.DA_ParisRuinCatalog\n")
