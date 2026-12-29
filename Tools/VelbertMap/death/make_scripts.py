"""Writes scripts/*.txt for play_script.sh. Site 1 of the test map lies at (-12000, 12000), site 2 at (-3000, 12000)."""
import os

HERE = os.path.dirname(os.path.abspath(__file__)) + "/scripts/"
B = "/Game/RTS_Survival/Blueprints/"
V = B + "GroundVehicles/TrackBasedVehicle/"
S = B + "Squads/Ger/"
path = lambda p: p + "." + p.rsplit("/", 1)[1] + "_C"
PZ4, HETZER = path(V + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H"), path(V + "Ger_Light/Hetzer/Flame/Ger_Vehicle_Hetzer_Flame")
HARVESTER, T34 = path(V + "Ger_Light/Panzer1/Ger_Harvester_Panzer1"), path(V + "Rus_Medium/T34/Harvest/Pastukh/Rus_Vehicle_T34_76_Pastukh")
FLAME, JAGER, LMG = (path(S + "Barracks_Infantry/" + p) for p in ("FlameSquad/Squad_Ger_FlameTroopers", "JagerTrupp/Squad_Ger_JagerTrupp", "LMGSquad/Squad_Ger_LMG"))
X, Y = -12000, 12000


def write(name, rows, note):
    rows.sort(key=lambda r: r[0])
    with open(HERE + name + ".txt", "w", newline="\n") as f:
        f.write("# %s Written by make_scripts.py.\n" % note + "".join("%.2f %s\n" % r for r in rows))


def times():
    """How long each unit needs. One after the other at site 1; the canister is made whole through the checkpoint."""
    rows, t, step = [], 3, 145
    trials = [("pz4", [(PZ4, 3000, 0)], False), ("three", [(PZ4, 3000, 0), (PZ4, 3100, 900), (PZ4, 3100, -900)], False), ("jager", [(JAGER, 2700, 0)], True),
              ("lmg", [(LMG, 2700, 0)], True), ("flame", [(FLAME, 2700, 0)], True), ("hetzer", [(HETZER, 2700, 0)], True), ("nobody", [], False)]
    for n, (tag, units, ordered) in enumerate(trials):
        rows += [(t, "exec ke * SetVelbertState 0 true"), (t + 1, "exec VEL.Death.Salvo 1")]
        for k, (kind, dx, dy) in enumerate(units):
            rows.append((t + 2, "unit %s%d 1 %d %d 180 %s" % (tag, k, X + dx, Y + dy, kind)))
            if ordered:
                rows.append((t + 12, "attack %s%d Velbert_Demeter_1_%d" % (tag, k, n + 1)))
            rows.append((t + step - 9, "move %s%d %d %d" % (tag, k, 14000, -14000 + 900 * (n + k))))
        rows += [(t + k, "exec VEL.Death.Report") for k in range(10, step - 5, 5)] + [(t + step - 10, "report " + tag)]
        t += step
    write("times", rows + [(t, "quit")], "Clearing times.")


def ramp():
    """Somebody holds the foot of the ramp: squads and tanks stand at the canister. Leaves at 4, 7 and 9.5 s, and one that stays."""
    rows, t = [], 3
    for n, wait in enumerate((4, 7, 9.5, None)):
        rows += [(t, "exec ke * SetVelbertState 0 true")]
        for tag, kind, dx, dy in (("man", LMG, 350, 650), ("tank", PZ4, -700, 900)):
            rows.append((t + .5, "unit %s%d 1 %d %d 0 %s" % (tag, n, X + dx, Y + dy, kind)))
        rows += [(t + 6, "report before%d" % n), (t + 6, "exec VEL.Death.Salvo 1")]
        if wait:
            rows += [(t + 6 + wait, "move man%d %d %d" % (n, X + 500, Y + 4600)), (t + 6 + wait, "move tank%d %d %d" % (n, X - 700, Y + 4600))]
        rows += [(t + 6 + k, "report at%d_%d" % (n, k)) for k in (10, 14, 18, 24, 30)] + [(t + 40, "exec VEL.Death.End")]
        rows += [(t + 41, "move man%d 14000 %d" % (n, -14000 + n * 900)), (t + 41, "move tank%d 12000 %d" % (n, -14000 + n * 900))]
        t += 70
    write("ramp", rows + [(t, "quit")], "The foot of the ramp.")


def sides():
    """Both sides burn in it, nobody fires at it while an enemy is near, a harvester beside it, one that drives through, and the way is free."""
    rows = [(3, "exec VEL.Death.Light 1"), (4, "exec VEL.Death.Report"), (5, "exec VEL.Death.Salvo 1")]
    rows += [(6, "unit ours 1 %d %d 0 %s" % (X + 1100, Y + 700, PZ4)), (6, "unit theirs 2 %d %d 180 %s" % (X - 700, Y + 1100, T34))]   # their shells pass the knot by 9 m
    rows += [(6, "unit away 1 %d %d 0 %s" % (X + 1000, Y + 4800, HARVESTER)), (6, "unit through 1 %d %d 180 %s" % (X + 4300, Y - 900, HARVESTER))]
    rows += [(24, "move through %d %d" % (X - 4300, Y - 900))]
    rows += [(k, "report t%d" % k) for k in range(12, 80, 4)] + [(k, "exec VEL.Death.Report") for k in range(12, 80, 4)]
    write("sides", rows + [(82, "quit")], "Both sides.")


def quiet():
    """The fire rule: a German tank and a Soviet tank out of each other's reach but near the growth, then the Soviet one alone."""
    rows = [(3, "exec VEL.Death.Salvo 1"), (3, "exec VEL.Death.Salvo 2"), (4, "unit pz 1 %d %d 180 %s" % (X + 3000, Y, PZ4)),
            (4, "unit rus 2 %d %d 180 %s" % (X + 3000, Y + 6500, T34)), (4, "unit alone 2 %d %d 90 %s" % (-3000, 8900, T34))]
    rows += [(k, "exec VEL.Death.Report") for k in range(12, 70, 3)] + [(k, "report q%d" % k) for k in range(12, 70, 9)]
    write("quiet", rows + [(72, "quit")], "Who shoots at it.")


def soviet():
    """Shield's own units alone in the growth: what it does to them without a German shell."""
    mosin = path(B + "Squads/Rus/Rus_Squad_Mosin")
    rows = [(3, "exec VEL.Death.Salvo 1"), (4, "unit squad 2 %d %d 180 %s" % (X + 600, Y + 600, mosin)), (4, "unit tank 2 %d %d 180 %s" % (X + 700, Y - 800, T34))]
    rows += [(k, "report s%d" % k) for k in range(12, 44, 3)] + [(k, "exec VEL.Death.Report") for k in range(12, 44, 6)]
    write("soviet", rows + [(45, "quit")], "Only Soviet units in the growth.")


for work in (times, ramp, sides, quiet, soviet):
    work()


def real():
    """On the copy of Ger_Velbert: attack lanes w1..w3 through the growth, a harvester at Radixite 3, and the way free. MAP=.../Tests/VEL_DTH_RealMap"""
    lanes = {1: ((22400, -12400), (29000, -14700), (12000, -10700)), 2: ((22400, 8200), (21200, 3000), (12000, 12200)), 3: ((24600, 30800), (23900, 25600), (17000, 31900))}
    mosin = path(B + "Squads/Rus/Rus_Squad_Mosin")
    rows = [(2, "unit harv 1 17600 -9900 0 %s" % HARVESTER), (2, "unit guard 1 20300 -12200 0 %s" % LMG), (2, "unit gtank 1 20300 -11200 0 %s" % PZ4)]
    for n, (site, start, end) in lanes.items():
        t = 4 + 60 * (n - 1)
        rows += [(t, "unit dry%d 2 %d %d 180 %s" % (n, start[0], start[1], T34)), (t + 1, "move dry%d %d %d" % (n, end[0], end[1]))] if n > 1 else []
        rows += [(t, "exec VEL.Death.Light %d" % n), (t + 5, "exec VEL.Death.Salvo %d" % n)]
        rows += [(t + 9, "move guard 15000 -10900"), (t + 9, "move gtank 14000 -10900")] if n == 1 else []
        rows += [(t + 12, "unit wtank%d 2 %d %d 180 %s" % (n, start[0], start[1], T34)), (t + 12, "unit wmen%d 2 %d %d 180 %s" % (n, start[0] + 300, start[1] + 700, mosin))]
        rows += [(t + 18, "move wtank%d %d %d" % (n, end[0], end[1])), (t + 18, "move wmen%d %d %d" % (n, end[0], end[1]))]
    rows += [(k, "report r%d" % k) for k in range(8, 186, 3)] + [(k, "exec VEL.Death.Report") for k in range(8, 186, 6)]
    write("real", rows + [(188, "quit")], "The three attack lanes on the real map.")


real()


def lanes():
    """Waves 2 and 3 on the lane points of the layout, ordered on from about 25 m, as PathPointRadius of the mission does."""
    mosin = path(B + "Squads/Rus/Rus_Squad_Mosin")
    rows = []
    for n, t, start, points in ((2, 4, (21200, 2600), ((8, (21400, 11000)), (21, (16000, 12000)))),
                                (3, 60, (23900, 25600), ((8, (25000, 29600)), (12, (25200, 31900)), (17, (18600, 31900))))):
        rows += [(t, "exec VEL.Death.Salvo %d" % n), (t + 6, "unit tank%d 2 %d %d 90 %s" % (n, *start, T34)), (t + 6, "unit men%d 2 %d %d 90 %s" % (n, start[0] + 300, start[1] - 500, mosin))]
        rows += [(t + 4 + dt, "move %s%d %d %d" % (who, n, *p)) for dt, p in points for who in ("tank", "men")]
    rows += [(k, "report l%d" % k) for k in range(8, 112, 2)] + [(k, "exec VEL.Death.Report") for k in range(8, 112, 8)]
    write("lanes", rows + [(113, "quit")], "Waves 2 and 3 on their lane points.")


lanes()


def across(name, start, points, about):
    """A tank and a squad of the enemy at site 1, first cold, then through the growth."""
    mosin = path(B + "Squads/Rus/Rus_Squad_Mosin")
    rows = []
    for tag, t in (("c", 4), ("g", 60)):
        rows += [(t + 6, "unit tank%s 2 %d %d 167 %s" % (tag, *start, T34)), (t + 6, "unit men%s 2 %d %d 167 %s" % (tag, start[0] + 500, start[1] - 115, mosin))]
        rows += [(t + 10 + dt, "move %s%s %d %d" % (who, tag, *p)) for dt, p in points for who in ("tank", "men")]
    rows += [(56, "exec VEL.Death.Salvo 1")] + [(k, "report a%d" % k) for k in range(12, 116, 1)] + [(k, "exec VEL.Death.Report") for k in range(60, 116, 8)]
    write(name, rows + [(117, "quit")], about)


across("across", (29200, -14700), ((0, (24000, -12800)), (6, (16000, -11000))), "Wave 1 on the points of lane w1, cold and grown.")
across("head_on", (26800, -13412), ((0, (17600, -11302)),), "A tank and a squad straight at canister 1, cold and grown.")


def look_r6():
    """Round 6: the three stories at the zooms of terrain's pictures (usual: arm 30 m, 58 degrees; close: 17 m, 42 degrees), lit, torn, grown, dead."""
    sites = {1: (22400, -12400), 2: (22400, 8200), 3: (24600, 30800)}
    rows, t, n = [(1, "exec scalability 3"), (1.2, "exec ShowFlag.PostProcessMaterial 0")], 3, 0

    def shot(name, x, y, arm, pitch, wait):
        nonlocal t, n
        n += 1
        rows.extend([(t, "view %d %d 0 %d %d 0 90" % (x, y, arm, -pitch)), (t + wait, "shot %02d_%s" % (n, name))])
        t += wait + .5

    for k, (x, y) in sites.items():
        shot("site%d_usual" % k, x, y, 3000, 58, 9)
        shot("site%d_close" % k, x, y, 1700, 42, 3)
        shot("site%d_wide" % k, x, y, 5200, 58, 3)
    shot("dead_usual", -24300, 35200, 3000, 58, 9)
    for k, (x, y) in sites.items():
        rows.append((t, "exec VEL.Death.Light %d" % k))
        shot("site%d_lit" % k, x, y, 3000, 58, 7)
        rows.append((t, "exec VEL.Death.Salvo %d" % k))
        shot("site%d_torn" % k, x, y, 1700, 42, 4)
        shot("site%d_grown" % k, x, y, 3000, 58, 22)
    rows.append((t, "exec VEL.Death.End"))                         # locks every basket: only once, at the end
    for k, (x, y) in sites.items():
        shot("site%d_husk" % k, x, y, 1700, 42, 24 if k == 1 else 6)
    write("look_r6", rows + [(t + 1, "quit")], "The three stories on the copy of Ger_Velbert.")


look_r6()


def swaps():
    """Every new site: light, salvo, growth, husk, and whole again through the checkpoint. The report names state and meshes."""
    rows = [(3, "exec VEL.Death.Report")]
    for k in (1, 2, 3):
        t = 4 + (k - 1) * 5
        rows += [(t, "exec VEL.Death.Light %d" % k), (t + 2, "exec VEL.Death.Report"), (t + 3, "exec VEL.Death.Salvo %d" % k), (t + 4, "exec VEL.Death.Report")]
    rows += [(34, "exec VEL.Death.Report"), (35, "exec VEL.Death.End"), (37, "exec VEL.Death.Report"), (38, "exec ke * SetVelbertState 0 true"), (40, "exec VEL.Death.Report"), (41, "quit")]
    write("swaps", rows, "States of the three new sites.")


swaps()


def crush():
    """Round 6: a tank drives over the wagon and one through two trees of the orchard; getall names the props that are left (in the log)."""
    rows = [(3, "exec getall VelbertLivingProp Tags"), (3, "unit wagoner 2 22990 -14200 90 %s" % T34), (3, "unit woodman 2 24300 8070 180 %s" % T34)]
    rows += [(9, "move wagoner 22990 -11200"), (9, "move woodman 22500 7850"), (22, "move woodman 20400 8000"), (45, "exec getall VelbertLivingProp Tags"), (46, "quit")]
    write("crush", rows + [(k, "report c%d" % k) for k in range(8, 45, 2)], "Tanks over the wagon and the trees.")


crush()


def look_r7():
    """Round 7: the irregular mound of the empty canister, and site 3 with its darker iron and timber."""
    rows, t = [(1, "exec scalability 3"), (1.2, "exec ShowFlag.PostProcessMaterial 0")], 3
    for n, (name, x, y, arm, pitch, wait) in enumerate((("dead_usual", -24300, 35200, 3000, 58, 12), ("dead_close", -24300, 35200, 1700, 42, 4),
                                                        ("site3_usual", 24600, 30800, 3000, 58, 10), ("site3_close", 24600, 30800, 1700, 42, 4))):
        rows += [(t, "view %d %d 0 %d %d 0 90" % (x, y, arm, -pitch)), (t + wait, "shot %02d_%s" % (n + 1, name))]
        t += wait + .5
    write("look_r7", rows + [(t + 1, "quit")], "What round 7 changed.")


look_r7()


def look_r8():
    """Round 8: canister, box, sacks, bars close by, then the skin at the usual height and close, and the ground after it. Site 1 has all the parts."""
    rows, t = [(1, "exec scalability 3"), (1.2, "exec ShowFlag.PostProcessMaterial 0")], 3
    n = 0

    def shot(name, north, east, arm, pitch, wait, fov=90):
        nonlocal t, n
        n += 1
        rows.extend([(t, "view %d %d 0 %d %d 0 %d" % (22400 + north, -12400 + east, arm, -pitch, fov)), (t + wait, "shot %02d_%s" % (n, name))])
        t += wait + .5
    shot("parts_usual", 200, -100, 3000, 58, 12)
    shot("canister", 0, 0, 700, 45, 5, 60)
    shot("box", BOX[0], BOX[1], 330, 35, 4, 50)
    shot("goods", 420, -500, 700, 48, 4, 60)
    shot("bars", 520, -350, 420, 48, 4, 50)
    rows.append((t, "exec VEL.Death.Salvo 1"))
    shot("skin_young", 0, 0, 3000, 58, 13.5)
    shot("skin_usual", 0, 0, 3000, 58, 22)
    shot("skin_close", -1300, 700, 1700, 42, 3)
    shot("skin_rim", -1500, 0, 900, 42, 3)
    shot("skin_wide", 0, 0, 5200, 58, 3)
    rows.append((t, "exec VEL.Death.Salvo 2"))
    rows.append((t, "exec VEL.Death.Salvo 3"))
    for k, (x, y) in {2: (22400, 8200), 3: (24600, 30800)}.items():
        n += 1
        rows.extend([(t, "view %d %d 0 3000 -58 0 90" % (x, y)), (t + (34 if k == 2 else 6), "shot %02d_skin_site%d" % (n, k))])
        t += 34.5 if k == 2 else 6.5
    rows.append((t, "exec VEL.Death.End"))
    shot("drying", 0, 0, 3000, 58, 6)
    shot("dry", 0, 0, 3000, 58, 25)
    write("look_r8", rows + [(t + 1, "quit")], "Repaired textures, and the skin with roots.")


BOX = (350, -543)
look_r8()
