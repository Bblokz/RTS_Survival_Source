"""python make_short.py: writes short.txt, the last short picture job: the new heap on the road and on the barge, a grown bloom at two
pavements and across the tram line, frame times whole and part by part. Every view twice: textures may still be loading at the first. No fog of war."""
import sys
# two pavements, and across the tram line
KERBS, rows, t = ((8100, -22600, 1200), (4315, -20707, 1200), (9400, -23800, 1200)), [], 1.0


def do(text, after=0.0): rows.append((t + after, text))


def view(x, y, z, arm, yaw=-90, pitch=-52): do("view %d %d %d %d %d %d 60" % (x, y, z, arm, pitch, yaw))


def pair(name, first=5, step=5):
    global t
    do("shot %s_a" % name, first); do("shot %s_b" % name, first + step); t += first + step + 1


def measure(name):
    global t
    do("measure %s 200" % name, 4); t += 12


for c in ("scalability 3", "ShowFlag.PostProcessMaterial 0", "WAR.Death.Phase 2 instant"): do("exec " + c)
t = 2; view(-23500, 10342, -250, 3200); pair("s01_barge", 14); view(-23500, 10342, -250, 1800); pair("s01_barge_near")
for n, (x, y, z) in enumerate(KERBS, 1):
    view(x, y, z, 3200); do("shot s02_kerb%d_before" % n, 8); t += 9
    do("exec WAR.Death.Spill 3 %d %d %d" % (x, y, z)); do("shot s03_heap%d_a" % n, 4); do("shot s03_heap%d_b" % n, 7)
    view(x, y, z, 1800); rows[-1] = (t + 7.5, rows[-1][1]); do("shot s03_heap%d_near" % n, 10); rows.append((t + 10.5, "view %d %d %d 3200 -52 -90 60" % (x, y, z)))
    t += 36; pair("s04_grown%d" % n, 1, 4); view(x, y, z, 5200); pair("s04_grown%d_far" % n, 3, 3)
    do("exec WAR.Death.Ground"); do("exec WAR.Death.End"); t += 2
# four blooms around the first kerb, whole and part by part
view(8000, -22800, 1200, 5200); measure("none1")
for one, two in (("all1", "cover"), ("ears", "mound"), ("all2", "all3")):                       # a bloom lives 60 s: fresh ones for every two measurements
    for x, y in ((8100, -22600), (6000, -21000), (5600, -24600), (8800, -25200)): do("exec WAR.Death.Spill 3 %d %d 1200" % (x, y))
    t += 34
    for part in (one, two):
        if part[:3] == "all": measure(part); continue
        do("exec WAR.Death.Show %s 0" % part); measure("no_" + part); do("exec WAR.Death.Show %s 1" % part)
    do("exec WAR.Death.Plates"); do("exec WAR.Death.End"); t += 3
measure("none2"); do("quit", 1)
rows.sort(key=lambda r: r[0])
open(sys.path[0] + "/short.txt", "w", newline="\n").write("# Written by make_short.py.\n" + "".join("%.2f %s\n" % r for r in rows))
print("game seconds", t + 1, "rows", len(rows))
