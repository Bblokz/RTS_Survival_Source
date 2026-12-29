"""Writes views3.txt: a tusk and a root as the game dresses them, always at the same moments. Play it before and after a save of MF_PD_Skin: both must look the same."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
L = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "2 nest Nest_Arc 16200 -2700 9000 50", "3 exec ShowFlag.PostProcessMaterial 0", "3 view 16200 -2700 60 1200 -52 160 90"]
L += ["%d exec py %srest.py 2" % (20 + n, R) for n in range(14)]
L += ["40 spine 1 17700 -2700", "44 shot spine_root12", "44.5 view 17700 -2700 150 900 -40 160 90", "48 shot spine_tusk9", "48.5 view 17700 -2700 60 2500 -52 160 90", "51 shot spine_tusk25",
      "51.5 exec py %swears.py" % R, "53 quit"]
open(R + "views3.txt", "w").write("\n".join(L) + "\n")
