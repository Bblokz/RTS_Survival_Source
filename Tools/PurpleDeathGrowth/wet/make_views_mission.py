"""Writes views_mission.txt for match_shots/init_unreal.py: pictures inside a real match of the Paris mission, test case Artery, and a list of the materials worn.
Times count from the start of the match: nests open about 100 s after it, the heart about 145 s, the arteries are shot at about 230 s, the result comes at about 260 s."""
import sys
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/look/runs/%s/" % sys.argv[1]
VIEWS = [("nest30", "16200 -2700 60 3000 -52 160"), ("front20", "12600 -2600 40 2000 -45 20"), ("front35", "12600 -2600 40 3500 -50 20"),
         ("artery25", "600 -4400 60 2500 -52 60"), ("heart35", "-8300 -5000 60 3500 -65 0"), ("wide60", "11500 -1700 60 5800 -55 0")]
L, t = ["80 exec py %sfog_off.py" % R], 90.0
while t < 320:
    n = int(t)
    for name, view in VIEWS:
        L += ["%.1f view %s" % (t, view), "%.1f shot %s%03d_%s.png" % (t + 2.4, OUT, n, name)]; t += 3
    L.append("%.1f exec py %swears.py" % (t, R))
open(R + "views_mission.txt", "w", newline="\n").write("\n".join(L) + "\n"); print("%.0f s, %d pictures" % (t, sum(" shot " in a for a in L)))
