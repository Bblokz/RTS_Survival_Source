"""python make_fight.py: writes fight_a.txt and fight_b.txt, ten flame fights each (the mission is lost after about 1190 s). Plates always on;
in every second fight both men are made to kneel. The camera looks at the men: a soldier out of the picture keeps his last pose. The second game ends with a Panzer IV against a fresh bloom."""
import sys
SQ = "/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/FlameSquad/Squad_Ger_FlameTroopers.Squad_Ger_FlameTroopers_C"
TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
STEP = 66
for name in "ab":
    rows = [(0.5, "exec " + c) for c in ("WAR.Death.Hurt", "WAR.Death.FlameRays", "log LogRTSCoverFinder Verbose", "log LogRTSSquadUnitCover Verbose")]
    rows.append((0.7, "view 1900 21500 60 1700 -45 -90 60"))
    t = 1
    for n in range(10):
        if n:
            rows.append((t, "move squad%d 12000 %d" % (n - 1, 15000 + n % 8 * 500)))
        rows += [(t, "exec WAR.Death.End"), (t, "exec set WarsawDeathTuning FlameDamageFactor 2"), (t + 1, "exec WAR.Death.Spill 1 1500 21500 0"),
                 (t + 14, "unit squad%d 1 4500 21500 180 %s" % (n, SQ)), (t + 22, "exec WAR.Death.Order 4500 21500 1200"), (t + 22, "exec WAR.Death.Plates")]
        rows += [(t + k, "exec WAR.Death.Soldiers 1500 21500 3300") for k in range(20, STEP)]
        if n % 2:
            rows += [(t + k + 0.5, "exec WAR.Death.Kneel 1500 21500 1000") for k in range(25, 50)]
        t += STEP
    rows.append((t, "exec WAR.Death.End"))
    if name == "b":
        rows += [(t, "move squad9 12000 15000"), (t + 1, "exec WAR.Death.Spill 1 1500 21500 0"), (t + 8, "unit tank0 1 4700 21500 180 " + TANK),
                 (t + 18, "exec WAR.Death.Order 4700 21500 800")]
        t += 60
    rows.append((t + 1, "quit"))
    rows.sort(key=lambda r: r[0])
    open(sys.path[0] + "/fight_%s.txt" % name, "w", newline="\n").write("# Written by make_fight.py.\n" + "".join("%.2f %s\n" % r for r in rows))
    print(name, "game seconds", t)
