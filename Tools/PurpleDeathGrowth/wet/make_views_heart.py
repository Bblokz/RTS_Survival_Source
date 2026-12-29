"""Writes views_heart.txt: the closed and the open heart as a player sees it (camera of a match: 52 degrees down, yaw -90, arm 30 m and the longest, 52 m), then turned.
Nothing is swapped: the growth is dangerous, so the game's own code dresses everything. The other nests and arteries die before it opens, as in the mission."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "1 danger 1", "2 " + PY + "fog_off.py", "2 nest Nest_Tower -9000 -10300 9000 50", "2 nest Nest_Arc 16200 -2700 9000 50",
     "2 artery Artery_Arc 4017 -3983 16200 -2700 12500 -2400 10200 -3200 4700 -3900 600 -4400 -4300 -5000 -8300 -5000", "20 heart Heart -8300 -5000 11000 2000 15000 40"]
VIEWS = (("m30", "3000 -52 -90"), ("m52", "5200 -52 -90"), ("yaw0", "3500 -52 0"), ("yaw90", "3500 -52 90"), ("yaw180", "3500 -52 180"))
t = 120.0


def do(line, wait=0.0):
    global t
    L.append("%.2f %s" % (t, line)); t += wait


def pictures(state):
    for name, view in VIEWS:
        do("view -8300 -5000 300 %s 90" % view, .2)
        for _ in range(4):
            do(PY + "rest.py 2", .1)
        t_shot = 1.6
        globals().update(t=t + t_shot); do("shot heart_%s_%s" % (state, name), .4)


pictures("closed")
do("kill Artery_Arc"); do("kill Nest_Arc"); do("kill Nest_Tower", 4); do("vulnerable Heart 1", 4)
pictures("open"); do(PY + "wears.py", .3); do("quit")
open(R + "views_heart.txt", "w", newline="\n").write("\n".join(L) + "\n")
print("%.0f s, %d pictures" % (t, sum(" shot " in a for a in L)))
