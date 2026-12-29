"""Writes views3.txt for the before-and-after sheet: each camera shows the saved look and Warsaw's old look within a few seconds, so the cover stands equally far in both."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
SQUAD = "/Game/RTS_Survival/Blueprints/Squads/Ger/ArmoryUnlocked/Squad_Ger_HazmatVultures.Squad_Ger_HazmatVultures_C"
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "1 exec ShowFlag.PostProcessMaterial 0", "1 danger 1", "1 exec RTS.PurpleDevour.KeepNests",
     "2 nest Nest_Arc 16200 -2700 9000 50", "2 nest Nest_Invalides -16200 1600 9000 50", "2 nest Nest_Tower -9000 -10300 9000 50",
     "2 artery Artery_Arc 4017 -3983 16200 -2700 12500 -2400 10200 -3200 4700 -3900 600 -4400 -4300 -5000 -8300 -5000",
     "60 heart Heart -8300 -5000 11000 2000 15000 40", "64 vulnerable Heart 1", "66 view 11500 -1700 60 5800 -55 0 90"]
t = 120.0


def do(line, wait=0.0):
    global t
    L.append("%.2f %s" % (t, line)); t += wait


def rest(n=8):
    for _ in range(n):
        do(PY + "rest.py 2", .1)


# both looks once at the widest view, so that no picture waits for a material
do(PY + "swap.py old", .3); rest(12); do(PY + "swap.py live", .3); rest(12)
for name, view in (("sun35", "12500 -1200 40 3500 -58 0 90"), ("shade30", "-5900 -2400 60 2600 -52 0 90"), ("nest30", "16200 -2700 60 3000 -52 160 90"), ("heart35", "-8300 -5000 60 3500 -65 0 90"),
                   ("wide60", "11500 -1700 60 5800 -55 0 90"), ("units20", "10900 -2000 60 2000 -52 60 90")):
    if name == "units20":          # late: the cover takes a tank that stands in it
        do("unit squad 1 11000 -1500 0 " + SQUAD); do("unit tank 1 10800 -2600 200 " + VEH)
    do("view " + view, 1); rest(); t += .5
    do("shot wet_" + name, .3); do(PY + "swap.py old", .2); rest(); t += .5
    do("shot old_" + name, .3); do(PY + "swap.py live", .2)
do("quit")
open(R + "views3.txt", "w", newline="\n").write("\n".join(L) + "\n"); print("%.0f s, %d pictures" % (t, sum(" shot " in a for a in L)))
