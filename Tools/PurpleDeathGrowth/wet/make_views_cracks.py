"""Writes views_cracks.txt: the broken ground of the tusk under three tanks (pd-spines' places and camera), once per strength of the light in the cracks, then a scythe and a quill in the open.
usage: make_views_cracks.py live | <strength> <strength> ...      front = 30 m, far = the longest zoom, near = 15 m"""
import sys
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY, TANK = "exec py " + R, "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
PLACES = ((-8561, -6727, 90, "front"), (-9314, -6714, 0, "side"), (-10053, -6857, 270, "rear"))
A, FAR, NEAR = "view -9314 -6760 20 3000 -55 270 80", "view -9314 -6760 20 5200 -52 270 90", "view -8561 -6727 20 1500 -45 270 60"
L = ["1 exec r.ProfileGPU.ShowUI 0", "1 start", "1 exec scalability 3", "2 danger 1", "2 " + PY + "fog_off.py", "3 nest Nest_Tower -9000 -10300 9000 60", "79 " + A]
L += ["80 unit %s 1 %d %d %d %s" % (n, x, y, yaw, TANK) for x, y, yaw, n in PLACES]
t, looks = 104.0, sys.argv[1:]
if looks[0] != "live":          # one attack before the pictures: the trial's shaders compile then
    L += ["84 spine 1 -9314 -6714", "84.6 " + PY + "cracks.py " + looks[0], "84.7 " + PY + "rest.py 4"]


def add(at, line):
    L.append("%.2f %s" % (at, line))


for n, look in enumerate(looks):
    if look != "live":
        add(t - 1.5, PY + "cracks.py " + look); add(t - 1.4, PY + "rest.py 4")
    name = "c" + look.replace(".", "p")
    add(t - .3, "shot %s_before" % name)
    for x, y, _, _ in PLACES:
        add(t, "spine 1 %d %d" % (x, y))
    for s in (.25, .5, 1.0, 1.5):
        add(t + s, "shot %s_%03d" % (name, round(s * 100)))
    add(t + 1.6, FAR); add(t + 2.1, "shot %s_far_210" % name); add(t + 2.2, NEAR); add(t + 2.8, "shot %s_near_280" % name); add(t + 2.9, A)
    for s in (3.4, 3.7, 4.1):
        add(t + s, "shot %s_%03d" % (name, round(s * 100)))
    t += 13
if looks[0] != "live":
    add(t - 1.5, PY + "cracks.py " + looks[len(looks) // 2])
add(t - 1.2, "view -9314 -7600 60 2400 -50 270 80"); add(t, "spine 2 -9750 -7600"); add(t, "spine 3 -9000 -7750")
for s in (.5, 1.0, 1.4, 2.5, 4.0):
    add(t + s, "shot open_%03d" % round(s * 100))
add(t + 5, "quit")
L.sort(key=lambda a: float(a.split()[0]))
open(R + "views_cracks.txt", "w", newline="\n").write("\n".join(L) + "\n"); print("%.0f s, %d pictures" % (t + 5, sum(" shot " in a for a in L)))
