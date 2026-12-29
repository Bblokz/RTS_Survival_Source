"""Writes the pictures of the saved files from a fresh load: only what the game's own code puts on, nothing swapped. For views.txt (Coop_Paris) and views2.txt (pd-devour's eaten house, with the catalogue)."""
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
PY = "exec py " + R
TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
HEAD = ["1 start", "1 exec r.ProfileGPU.ShowUI 0", "1 exec scalability 3", "1 exec ShowFlag.PostProcessMaterial 0", "1 danger 1", "1 exec RTS.PurpleDevour.KeepNests"]


class List:
    def __init__(self, start, t):
        self.L, self.t = HEAD + start, t

    def do(self, line, wait=0.0):
        self.L.append("%.2f %s" % (self.t, line)); self.t += wait

    def rest(self, n=8):
        for _ in range(n):
            self.do(PY + "rest.py 2", .1)

    def write(self, name):
        self.do(PY + "wears.py", .2); self.do(PY + "coat.py count", .2); self.do("quit")
        open(R + name, "w", newline="\n").write("\n".join(self.L) + "\n"); print("%s %.0f s, %d pictures" % (name, self.t, sum(" shot " in a for a in self.L)))


a = List(["2 nest Nest_Arc 16200 -2700 9000 50", "3 view 17700 -2700 150 1100 -35 160 90"], 60.0)
a.rest(); a.do("spine 1 17700 -2700", 3); a.rest(); a.t += 14
a.do("spine 1 17700 -2700", 2.9); a.do("shot tusk", 12)
for name, view in (("root", "16200 -2700 60 1200 -52 160 90"), ("ground30", "16200 -2700 60 3000 -52 160 90"), ("ground60", "16200 -2700 60 6000 -52 160 90")):
    a.do("view " + view, .2); a.rest(); a.t += 2; a.do("shot " + name, .3)
a.do("unit coated 1 -5800 -200 90 " + TANK, .2); a.do("view -5800 -200 100 1200 -45 0 90", 3); a.do(PY + "coat.py liveshare 0.9 290 0 -5800 -200", .2); a.rest(); a.t += 2; a.do("shot tank12", .3)
a.write("views.txt")
b = List(["2 nest Nest_Tower -9000 -10300 9000 150", "42 view -8363 -13181 500 4200 -42 180 90"], 82.0)
b.rest(); b.t = 88; b.do("shot house42", .1); b.do("view -8363 -13181 500 2500 -35 180 90", 2); b.do("shot house25", .3)
b.t = 262; b.do("view -8750 -13181 60 2500 -42 180 90", .2); b.rest(); b.t += 2; b.do("shot heaps25", .2); b.do("view -8750 -13181 60 900 -42 180 90", 2.4); b.do("shot heaps9", .2)
b.do("view -10208 -15191 45 2500 -45 180 90", 2.4); b.do("shot dust", .2); b.do("view -8750 -13181 60 2500 -42 180 90", 1); b.do("kill Nest_Tower")
start = b.t
for after in (22, 28, 32, 40):
    b.t = start + after; b.do("shot dry_%02d" % after, .2)
b.write("views2.txt")
