"""python make_final.py: writes final.txt (pictures, frame times, a drawn flame squad) and final_dry.txt (the same without pictures and measures).
Every view is taken twice: textures may still be loading at the first. No fog of war."""
import sys
U = "/Game/RTS_Survival/Blueprints/"
P4 = U + "GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
SQ = U + "Squads/Ger/Barracks_Infantry/FlameSquad/Squad_Ger_FlameTroopers.Squad_Ger_FlameTroopers_C"
R5 = U + "Environment/Warsaw/Death/Tests/BP_DEA_WheatRound5.BP_DEA_WheatRound5_C"
# field that the tank crosses, start and goal, from cross.txt
TANK = dict(start=(22000, -23700, 180), goal=(16800, -23700), look=(19400, -23700))
rows, t = [], 1.0


def do(text, after=0.0): rows.append((t + after, text))


def view(x, y, z, arm, yaw=-90, pitch=-52): do("view %d %d %d %d %d %d 60" % (x, y, z, arm, pitch, yaw))


def pair(name, first=5, second=6):
    global t
    do("shot %s_a" % name, first); do("shot %s_b" % name, first + second); t += first + second + 1


def measure(name):
    global t
    do("measure %s 200" % name, 5); t += 13


for c in ("scalability 3", "ShowFlag.PostProcessMaterial 0", "WAR.Death.Hurt", "WAR.Death.FlameRays"): do("exec " + c)
t = 2; view(25800, -18200, 1200, 5200, -160); pair("n01_main_gate", 14)
view(27977, -18777, 1200, 3200); pair("n02_field1")
# the soil under every field, and field 4 as terrain's editor picture shows it (looking along +X)
view(13700, -10800, 1200, 3200); pair("n02_field4"); view(13500, -10500, 1200, 5200, 0, -55); pair("n02_field4_like_terrain")
for n, (x, y) in {2: (24200, -11700), 3: (26600, -12600), 5: (10100, -21600), 6: (19400, -23700)}.items(): view(x, y, 1200, 3200); pair("n02_field%d" % n)
# a tank through the field, and its lane
view(*TANK["look"], 1200, 3200); do("unit drive 1 %d %d %d %s" % (*TANK["start"], P4)); t += 6
do("move drive %d %d" % TANK["goal"])
for k in range(3, 16, 2): do("shot n03_tank_%02d" % k, k)
t += 17; pair("n04_lane"); do("move drive 14000 -14900")
# four blooms beside field 5, every stage
t += 1; do("exec WAR.Death.Phase 2 instant"); view(8000, -22800, 1200, 5200); measure("before_a"); measure("before_b")
for x, y in ((8100, -22600), (6000, -21000), (5600, -24600), (8800, -25200)): do("exec WAR.Death.Spill 3 %d %d 1200" % (x, y))
view(8100, -22600, 1200, 3200); do("shot n05_heap_a", 4); do("shot n05_heap_b", 9); do("shot n06_growing_a", 18); do("shot n06_growing_b", 22); t += 30
pair("n07_full"); view(8900, -22200, 1200, 3200); pair("n08_full_beside_wheat")
view(8000, -22800, 1200, 5200); measure("full_a"); measure("full_b"); pair("n09_four_blooms", 1, 3)
do("exec WAR.Death.End"); view(8100, -22600, 1200, 3200); do("shot n10_withering", 5); do("shot n11_withered", 16); t += 18
do("exec WAR.Death.Phase 3 instant"); view(10100, -21600, 1200, 3200); pair("n12_dead_field"); view(25800, -18200, 1200, 5200, -160); pair("n13_main_gate_dead")
do("exec WAR.Death.Phase 0 instant")
# all fields of the glacis, then two of them closer
for name, look in (("all", (19000, -17200, 1200, 17000, -90, -60)), ("two", (25400, -12200, 1200, 5200))):
    for n, fields in enumerate(("none", R5, "map", "none", R5, "map")):
        view(*look); do("exec WAR.Death.Fields " + fields); label = "%s_%s%d" % (name, {"none": "none", "map": "new"}.get(fields, "round5"), n // 3 + 1)
        measure(label)
        if n < 3: do("shot n14_" + label, .5); t += 2
do("exec WAR.Death.Fields map")
# the flame squad, drawn and in view: the time the player sees. Twice with factor 1, three times with factor 2
for n, factor in enumerate((1, 1, 2, 2, 2)):
    do("exec set WarsawDeathTuning FlameDamageFactor %d" % factor)
    if n: do("move squad%d 12000 %d" % (n, 15000 + n * 800))
    do("exec WAR.Death.End"); view(2300, 21500, 0, 3200); do("exec WAR.Death.Spill 1 1500 21500 0", 1); do("unit squad%d 1 4500 21500 180 %s" % (n + 1, SQ), 14)
    do("exec WAR.Death.Order 4500 21500 1200", 22)
    for k in range(20, 74, 2): do("exec WAR.Death.Soldiers 1500 21500 3500", k)
    for k in range(88, 288): do("exec getall PurpleDeathHealthComponent M_FireThresholdState", k * .25)
    if n == 0:
        for k in (28, 32, 36, 40, 46): do("shot n15_squad_%d" % k, k)
    t += 76
do("exec set WarsawDeathTuning FlameDamageFactor 5"); do("quit", 1)
rows.sort(key=lambda r: r[0])
for name, dry in (("final", 0), ("final_dry", 1)):
    with open(sys.path[0] + "/%s.txt" % name, "w", newline="\n") as f:
        f.write("# Written by make_final.py.\n" + "".join("%.2f %s\n" % r for r in rows if not (dry and r[1].split()[0] in ("shot", "measure"))))
print("game seconds", t + 1, "rows", len(rows))
