"""Plays the mechanisms of the mission one by one in headless games and looks for the log lines each must leave.

    python check_play.py script [part...]              prints the script for game.sh
    python check_play.py read <game log> [part...]     one line per part, exit code 1 when something is missing

A row: name, script (starts with Go), lines that must come (regular expressions), lines that must not come.
"""
import re
import sys

S = r"script \[State\].*"
# One push of a battle: films cut, the order given again, then a count.
# The army of an average player at 25:40 (2,275 radixite + 645 parts), see Saved/Warsaw/mission/army.md; the guard stays at the headquarters.
ARMY = "Tank_PzIV_G*2 Tank_Stug Tank_Wespe Squad_Ger_SturmPionieren Squad_Ger_LMGSquad Squad_Ger_JagerTruppKar98k"
GUARD = "Tank_PzIII_M*2 Squad_Ger_JagerTruppKar98k*2"
# Second half: a single unit lands 18 m left of the point (column 0 of 5), so the three tanks stand outside the closed second way.
SIGHT = ("Go GateFight;Cut;Disband;%sSpawn 264,-190 Tank_PzIV_G*10;Wait 16;Units;Groups;Sight 60;Wait 62;Army;Sight 60;March g_gate;Wait 62;"
         "Go GateFight;Cut;Disband;%sSpawn 159,-99 Tank_PzIV_G;Spawn 150,-104 Tank_PzIV_G;Spawn 168,-93 Tank_PzIV_G;Wait 16;Units;Groups;Sight 60;Wait 62;Army;Quit")
FAIR = "Go %s;Cut;Disband;Record;Reveal Sight;Spawn hq " + GUARD + ";Spawn %s " + ARMY + ";Wait 15;Units;Groups;Fight %s;" + "Cut;Wait 30;State;" * 24 + "Units;Groups;Army"
# What the running income (70 %) buys from 25:40 on, by army.py: seconds after the first order, units. They drive over from the headquarters.
WALL = ("Go GateFight;Cut;Disband;Record;Reveal Sight;%sSpawn 134,-135 Squad_Ger_LMGSquad*2;Spawn 130,-180 Tank_PzIV_G*3;Wait 14;Army;Groups;Sight 45;Wait 47;"
             "Army;Groups;March g_gate;Sight 60;Wait 62;Army;Wait 30;Army;Wait 30;Army;Groups;State")
WALL_OUT = ("Go GateFight;Cut;Disband;Record;Reveal Sight;%sSpawn 134,-117 Squad_Ger_LMGSquad;Spawn 150,-110 Squad_Ger_LMGSquad;Spawn 120,-108 Tank_PzIV_G;"
            "Wait 14;Army;Sight 60;Wait 62;Army;March g_gate;Sight 60;Wait 20;Army;Wait 20;Army;Wait 22;Army;Groups;State")

LATER = {3: "Tank_PzIV_G Squad_Ger_LMGSquad Tank_Stug", 11: "Tank_PzIV_G Squad_Ger_LMGSquad Tank_Stug Squad_Ger_SturmPionieren",
         18: "Tank_PzIV_G Tank_Wespe Squad_Ger_JagerTruppKar98k"}


def normal(before, pockets, point, goals):
    """A battle of 13 minutes as an average player has it: two fed pockets, the dump gone, new units as the income pays them."""
    fed = lambda word: "".join("%s %s;" % (word % pocket, number) for pocket, number in ((p, 70 if "Food" in word else 1) for p in pockets))
    text = "%s;Cut;Garrison g_dump;Blow AmmoDump;%sDisband;Record;Reveal Sight;Spawn hq %s;Spawn %s %s;Wait 15;Units;Groups;State;Fight %s Groups=3;" % (
        before, fed("Food %s"), GUARD, point, ARMY, goals)
    for half_minute in range(26):
        text += "Spawn hq %s;Wait 10;Join;" % LATER[half_minute] if half_minute in LATER else ""
        text += fed("Feed %s") if half_minute % 4 == 3 else ""
        text += "Cut;Wait %d;State;" % (20 if half_minute in LATER else 30)
    return text + "Units;Groups;Army"


ATTACK = "Cut;March %s Guard;Wait 25;Cut;Units;State;"

PARTS = {
    # The clock stands still while the opening film runs.
    "film": ("Go Start;State;Wait 6;State;Cut;Wait 5;State", [r"film Opening", S + r"clock=[5-9]\b"], []),
    "truck": ("Go LandingHeld;Cut;Food Power 40;Wait 40;Trucks;Wait 40;Trucks;Wait 40;Trucks;State", [r"truck .* to ", r"truck delivered to .*eaten=1", r"event PocketFed"], [r"order refused"]),
    # The mission shows nothing of its own over the battlefield; its plate stands in the tactical map and sends trucks elsewhere.
    # Go has no film: the clock and the food run while the forces come in, so a slow run reads less food. In a real start they stand still.
    "plate": ("Go LandingHeld;Cut;Food Power 40;Wait 3;Plate;Press OldTown;Wait 2;Map;Wait 1;Plate;Feed Brewery 1;Wait 2;Plate;Press Brewery;"
              "Map;Wait 1;Plate;Map;Wait 1;Plate;Map;Kill Power;Cut;Wait 2;Map;Wait 1;Plate;Press Power;Map;State",
              [r"places=Brewery:\w+,Power:\w+,Old Town:\w+, battlefield=none map=0 plate_in_map=0", r"press truck=1 goes_to=OldTown", r"truck \S+ to OldTown",
               r"map=1 plate_in_map=1 raw_keys=0 key=M reads .*Brewery\|0/3 trucks\|Food\|[67]\d%.*Power station\|0/3 trucks\|Food\|(3\d|40)%.*Truck 1\|On its way\|",
               r"map=1 plate_in_map=1 raw_keys=0 key=M reads .*Brewery\|1/3 trucks", r"press truck=1 goes_to=Brewery", r"Power station\|Fallen\|Food\|0%",
               r"press FAILED: no button to press"], [r"battlefield=Warsaw", r"press FAILED: no plate", r"raw_keys=[1-9]"]),
    # The same buttons with the mouse. Run it with -dpcvars=Slate.SkipWidgetDrawingInHeadlessMode=0. A closed map takes no click.
    "click": ("Go LandingHeld;Cut;Food Power 40;Wait 3;Map;Wait 2;Click OldTown;Wait 2;Click Brewery;Wait 1;Plate;Map;Wait 1;Click OldTown;State",
              [r"click truck=1 goes_to=\S*OldTown", r"click truck=1 goes_to=\S*Brewery", r"click FAILED: "], [r"click FAILED: no plate"]),
    # The advisor says where a new truck goes, and that a raid holds it up.
    "truckwords": ("Go LandingHeld;Cut;Send Brewery;Truck;Wait 2;Block Brewery;Wait 12;Send Power;Wait 2;Truck;Wait 4;State",
                   [r"cue name=Warsaw_Truck_To_Brewery n=0 result=queued", r"cue name=Warsaw_Truck_Blocked n=0 result=queued",
                    r"cue name=Warsaw_Truck_To_Power n=0 result=queued"], [r"result=no_row"]),
    "convoy": ("Go FirstConvoy;Cut;Wait 200;State", [r"convoy 1 road=\w+ tier=\d started=1", r"convoy 1 ended outcome="], []),
    "raid": ("Go PowerJoined;Cut;Raid OldTown;Wait 150;State", [r"raid target=\w*OldTown", r"pocket_blocked pocket=\w*OldTown blocked=1"], []),
    "clear": ("Go TwoRaids;Cut;Wait 8;Clear Brewery;Wait 3;State", [r"pocket_blocked pocket=\w*Brewery blocked=0"], []),
    # Not a pass or fail of the logic: the starting force attacks the raid at the brewery on its own for three minutes.
    # Its units need 12 s to appear, and without Reveal nobody sees anybody in a run without a graphics card.
    "fight": ("Go TwoRaids;Cut;Reveal;Wait 16;March pocket_brewery;Wait 60;Units;Groups;Wait 60;Units;Groups;Wait 60;Units;Groups;State", [r"script \[Groups"], []),
    "join": ("Go FirstConvoy;Cut;Feed Brewery 3;Wait 3;Cut;Wait 3;State", [r"event PocketJoined .*Brewery"], []),
    "fall": ("Go LandingHeld;Cut;Food Power 1;Wait 5;Cut;Wait 3;State", [r"event PocketFallen .*Power"], []),
    "dump": ("Go GateFight;Cut;Wait 12;Blow AmmoDump;Wait 5;State", [r"battery ammo=0 guns=[1-9]"], []),
    "division": ("Go LateDivision;Cut;Wait 100;State;Units", [r"event LateDivisionCalled", r"event LateDivisionEnters"], []),
    "junction": ("Go LateDivision;Cut;Blow RailJunction;Wait 100;State", [r"event LateDivisionCalled"], [r"event LateDivisionEnters"]),
    "gate": ("Go GateFight;Cut;Assault;Wait 2;Breach;Wait 3;Cut;Wait 5;State", [r"event Breached", S + r"stage=Citadel"], []),
    "second": ("Go SecondWay;Cut;Breach Second;Wait 3;Cut;Wait 46;State", [r"event Breached", r"event GateGarrisonToCourt", r"gate_garrison_to_court units=[1-9]"], []),
    "silos": ("Go VaultLastMinute;Cut;Vault 121;Wait 3;Vault 2;Wait 8;Cut;Wait 6;State",
              [r"event SiloBurnt", r"event Lost", r"result won=0 .*vaultburnt=1"], [r"result won=1"]),
    # Shot to pieces with nobody near: counts as done, with the consequences.
    "shelled": ("Go GateFight;Cut;Wait 12;Shell WAR_Dump;Wait 5;Shell WAR_Dump;Wait 3;State", [r"event SiteDone .*AmmoDump", r"battery ammo=0 guns=[1-9]", S + r"sites=\S*AmmoDump"], []),
    "wrecked": ("Go LateDivision;Cut;Shell WAR_Junction;Wait 75;State", [r"event SiteDone .*RailJunction", r"event LateDivisionCalled"], [r"event LateDivisionEnters"]),
    # A road in the air: the convoy does not count and comes again on the other road.
    "noconvoy": ("Go PowerJoined;Cut;Convoy Broken;Skip 120;Wait 30;State", [r"convoy (\d+) never appeared comes_again=1", r"convoy \d+ appeared"], []),
    # The truck stops before the grain through ripening, life and drying, then delivers.
    "bloom": ("Go LandingHeld;Cut;Wait 8;Spill 60;" + "Wait 6;Trucks;" * 9 + "Wait 60;Trucks;State",
              [r"truck .* waits for a bloom", r"truck .* drives on, the road is dry", r"truck delivered to "], [r"order refused"]),
    # The road closes while the truck waits for the bloom: it must not move until the grain is dry.
    "bloomblock": ("Go LandingHeld;Cut;Wait 8;Spill 60;Wait 12;Block Brewery;" + "Wait 6;Trucks;" * 12 + "State",
                   [r"truck .* waits for a bloom", r"pocket_blocked pocket=\w*Brewery blocked=1", r"truck .* drives on, the road is dry"], [r"order refused"]),
    # The road is closed first, the bloom lies on the way to the waiting place.
    "bloomway": ("Go LandingHeld;Cut;Block Brewery;Wait 5;Spill 60;" + "Wait 6;Trucks;" * 12 + "State",
                 [r"pocket_blocked pocket=\w*Brewery blocked=1", r"truck .* waits for a bloom", r"truck .* drives on, the road is dry"], [r"order refused"]),
    # The way to the yard of each pocket: the search from the headquarters, then one truck that really drives there.
    "goals": ("Go LandingHeld;Cut;Wait 8;Goals;" + "".join("Truck;Wait 2;Send %s;Wait 100;Trucks;" % p for p in ("Brewery", "Power", "OldTown")) + "Goals;State",
              [r"Brewery off=\S+ bare=\d reached=1", r"Power off=\S+ bare=\d reached=1", r"OldTown off=\S+ bare=\d reached=1",
               r"truck delivered to \S*Brewery", r"truck delivered to \S*Power", r"truck delivered to \S*OldTown"],
              [r"order refused", r"no way for a truck"]),
    # An army that only gets march orders, from the landing through the gate to the vault. No Assault, Breach or Win.
    # Each new force stands for what the headquarters builds in twenty minutes, one of them guards it; Feed stands for the trucks a
    # player captures. The dump goes first, as a player would do it.
    "battle": ("Go LandingHeld;Cut;Reveal;Reinforce GateFight slip_m;Reinforce GateFight hq;Wait 15;Units;March g_karowa Guard;Wait 60;Units;"
               "Feed Brewery 3;Wait 3;Cut;Feed Power 3;Wait 3;Cut;March g_senat Guard;Wait 70;Units;"
               "Reinforce GateFight g_senat;Reinforce GateFight cp_oldtown;Wait 15;March cp_gate_road Guard;Wait 60;Units;Groups;"
               "Reinforce GateFight cp_gate_road;Wait 15;March g_dump Guard;Wait 60;March dump Guard;Wait 30;Units;State;"
               "Reinforce GateFight cp_gate_road;Reinforce GateFight cp_dump_road;Reinforce GateFight hq;Wait 15;March g_gate Guard;Wait 50;Units;"
               "March g_gate Guard;Wait 40;Units;Groups;State;"
               + "Cut;March dz_breach Guard;Wait 20;" * 2 + "Cut;Units;State;" + "Cut;March vault Guard;Wait 25;Cut;Units;State;" * 9 + "Groups;Army",
               [r"garrison_dead point=g_gate", r"event Breached", r"event Won", r"result won=1"], []),
    # Real battles: only march orders, the army of the checkpoint, four units guard the headquarters. Record writes every loss.
    # a: brewery and power station joined, ten units in two waves. a_reserve: junction blown, ten more cross the river as second wave.
    "battle_a": ("Go GateFight;Cut;Record;Reveal;Reinforce GateFight hq 4;Wait 15;Units;Groups;March g_gate Guard Half;Wait 40;Units;"
                 "March g_gate Guard;Wait 45;Units;Groups;State;" + ATTACK % "dz_breach" * 3 + ATTACK % "vault" * 14 + "Groups;Army",
                 [r"garrison_dead point=g_gate", r"event Breached", r"event Won", r"result won=1"], []),
    "battle_a_reserve": ("Go GateFight;Cut;Record;Reveal;Blow RailJunction;Reinforce GateFight hq 4;Reinforce GateFight slip_m;Wait 15;Units;Groups;"
                         "March g_gate Guard Half;Wait 60;Units;March g_gate Guard;Wait 60;Units;Groups;State;"
                         + ATTACK % "dz_breach" * 3 + ATTACK % "vault" * 14 + "Groups;Army",
                         [r"garrison_dead point=g_gate", r"event Breached", r"event Won", r"result won=1"], []),
    # b: all three joined, through the way the Old Town dug.
    "battle_b": ("Go SecondWay;Cut;Record;Reveal;Reinforce GateFight hq 4;Wait 15;Units;Groups;March dz_breach_2 Guard Half;Wait 40;Units;"
                 + ATTACK % "dz_breach_2" * 2 + ATTACK % "vault" * 16 + "Groups;Army",
                 [r"event Breached", r"event Won", r"result won=1"], []),
    # The judged battles: by the gate from the west avenue, and by the second way from the Old Town.
    "fair_a": (FAIR % ("GateFight", "rad_saxon", "g_gate dz_breach vault"), [r"event Breached", r"event Won"], []),
    # The battles that count: an average player. fair_a and fair_b stay as "poor": pockets that starve, the dump whole.
    # The first salvo of the battery on three tanks 5 to 7 m apart: standing, and driving off two seconds after the first warning.
    "salvo": ("Go GateFight;Cut;Wait 20;Disband;Record;Reveal;Kill Brewery;Kill Power;Kill OldTown;Slomo 2;Salvo Stand 14 g_senat;Cut;Salvo Move 14 g_senat",
              [r"salvo Stand sum", r"salvo Move sum", r"battle shell_landed"], []),
    # What the navigation still has to do, from the start of the mission and in the middle of it.
    # How far standing vehicles tremble, then a calm minute with their marks, without them and with them again (Saved/Profiling/CSV/war_marks_*).
    "still": ("Go TwoRaids;Cut;Wait 60;Tremble 10;Wait 15;Go Start;Cut;Wait 60;Tremble 10;Wait 15;" + "".join(
        "%sWait 20;Exec csvprofile startfile=war_marks_%s.csv;Exec csvprofile start;Wait 60;Exec csvprofile stop;Wait 5;Nav;" % s
        for s in (("", "on1"), ("Marks Off;", "off"), ("Marks On;", "on2"))), [r"tremble \S+ frames=", r"\[Marks Off\] \d+ standing", r"\[Nav\] t="], []),
    # What do idle tanks aim at before the closed gate and before the second way in, and how late does the fog tell who is seen?
    # sight runs without a graphics card; shots.sh ONLY=last plays the same with it (SIGHT below, without Reveal Sight).
    "sight": (SIGHT % ("Reveal Sight;", "Reveal Sight;"), [r"sight units_of=player", r"aim player=1", r"sight watch over"], []),
    # Does every unit stand on its post, turned the right way, and nobody inside a piece? Read with Saved/Warsaw/mission/tools/posts_read.py.
    "posts": ("Go Start;Cut;Wait 25;Groups;Exec getall CapsuleComponent RelativeLocation;Wait 45;Groups;Exec getall CapsuleComponent RelativeLocation;Exec getall SkeletalMeshComponent RelativeLocation",
              [r"g_n: .* holds", r"battery places=2"], [r"post_off_nav"]),
    # The pits and towers that stand on the map, each with its garrison taken away; then the island garrison dies while they live.
    "pits": ("Go Start;Cut;Record;Reveal;Garrison g_island;Garrison g_dump;Garrison g_court;Garrison g_gate;Garrison g_gategun;Wait 5;"
             "Spawn -72,112 Squad_Ger_LMGSquad;Spawn -45,88 Tank_PzIII_M;Spawn 270,-318 Squad_Ger_LMGSquad;Spawn 208,-126 Squad_Ger_LMGSquad;"
             "Wait 45;Units;Exec getall Rus_BXP_GuardTowerMG_Soviet_C Tags;Go Start;Cut;Record;Reveal;Spawn -35,50 Tank_PzIV_G*12;Wait 90;Units;Groups;"
             "Exec getall Rus_BXP_GuardTowerMG_Soviet_C Tags;Exec getall Rus_BXP_53KSectorPit_C Tags", [r"battle killed=", r"garrison_dead point=g_island"], []),
    # The Bofors alone: garrisons of the Citadel gone, the battery silent because the dump is gone.
    "bofors": ("Go Start;Cut;Wait 10;Record;Reveal;Shell WAR_Dump;Wait 5;Garrison g_court;Garrison g_gate;Garrison g_gategun;Garrison g_dump;"
               "Spawn 205,-122 Squad_Ger_LMGSquad Tank_PzI_Harvester;Wait 60;Units;Army;Exec getall Rus_BXP_Bofors_C Tags", [r"killed=\S+ of=1 by=Rus_BXP_Bofors"], [r"by=battery_152mm"]),
    # Back to the post after a fight; then the garrison that moves to the courtyard.
    "posts_back": ("Go Start;Cut;Wait 25;Groups;Reveal Sight;Spawn 100,-17 Tank_PzIV_G*3;Wait 45;Units;Groups;Disband;Wait 90;Groups;"
                   "Go SecondWay;Cut;Wait 30;Groups;Wait 60;Groups;Go TwoRaids;Cut;Wait 60;Groups",
                   [r"g_n: .* holds"], [r"post_off_nav", r"the layout has no point"]),
    # Does a garrison that was drawn off its post by weak tanks come back? posts_back killed the whole garrison and proved nothing.
    "bait": ("Go Start;Cut;Record;Wait 25;Groups;Reveal Sight;Spawn 60,33 Tank_PzI_Harvester*3;Spawn -188,362 Tank_PzI_Harvester*3;Spawn -30,-10 Tank_PzI_Harvester*2;"
             + "Wait 15;Groups;" * 4 + "Disband;" + "Wait 30;Groups;" * 4, [r"g_n", r"g_junction"], [r"post_off_nav"]),
    # Why did nobody at the Senate trench fire? First the three tanks of the part trench again, then one tank in the open before the trench (53,-158).
    "senate": ("Go Start;Cut;Record;Wait 30;Reveal Sight;%(p)s;Spawn 68,-129 Tank_PzIV_G*3;Wait 12;Army;Sight 40;Wait 42;%(p)s;Disband;Wait 10;"
               "Spawn 53,-140 Tank_PzIV_G;Wait 12;Army;Sight 40;Wait 42;%(p)s;Army;Groups" % {"p": "Exec getall CapsuleComponent RelativeLocation"},
               [r"sight watch over", r"g_senat"], [r"the layout has no point"]),
    # The part "wall" lands its two squads INSIDE the west bastion (a single unit of Spawn lies 18 m to the south). wall_on is the same with the rule of
    # the attack move on. wall_out and wall_out_on: two squads outside, where the player of battle A 3 stood, against the flank and at the curtain.
    "wall_on": (WALL % "LeaveWalls On;", [r"sight watch over", r"g_court"], [r"the layout has no point"]),
    "wall_out": (WALL_OUT % "", [r"sight watch over", r"g_court"], [r"the layout has no point"]),
    "wall_out_on": (WALL_OUT % "LeaveWalls On;", [r"sight watch over", r"g_court"], [r"the layout has no point"]),
    # In wall_out_on the battery killed both squads before they had their order. Now with the setting of the mission data, the ammunition dump gone
    # so that the battery is silent, and the order 5 s after the squads stand there.
    "wall_order": ("Go GateFight;Cut;Disband;Record;Reveal Sight;Garrison g_dump;Blow AmmoDump;Spawn 134,-117 Squad_Ger_LMGSquad;"
                   "Spawn 150,-110 Squad_Ger_LMGSquad;Spawn 120,-108 Tank_PzIV_G;Wait 14;Army;Sight 90;March g_gate;" + "Wait 15;Army;" * 6 + "Groups;State",
                   [r"sight watch over", r"g_court"], [r"the layout has no point"]),
    # Do the men in both Soviet trenches hit somebody, and does the game itself give them a place in the trench (M_CoverRuntimeState,
    # TrenchStandUp)? Soldiers in the open as bait: rifles do nothing to a tank, so the part senate cannot tell. Read with senate_men.py.
    "senate_men": ("Go Start;Cut;Record;Wait 30;Reveal Sight;%(p)s;Spawn 53,-140 Squad_Ger_LMGSquad;Spawn -150,150 Squad_Ger_LMGSquad;Wait 8;Army;"
                   "Sight 40;%(p)s;Wait 8;%(p)s;Wait 10;%(p)s;Wait 10;%(p)s;Wait 14;%(p)s;Army;Groups;Disband;Wait 30;%(p)s;Groups;State"
                   % {"p": "Exec getall SquadUnit M_CoverRuntimeState;Exec getall CapsuleComponent RelativeLocation"},
                   [r"sight watch over", r"g_senat", r"Squad_Ger_LMGSquad\] 1 units"], [r"the layout has no point", r"No such unit"]),
    # Outside the west wall with gate and second way closed: do soldiers and tanks hit the court through the wall, and does a plain
    # attack move to the gate stick there? Read with Saved/Warsaw/mission/tools/wall_read.py.
    "wall": (WALL % "", [r"sight watch over", r"g_court"], [r"the layout has no point"]),
    # The two Soviet trenches: soldiers at rest, then in a fight close by, then after it. Who is at the trench, who does not come back?
    "trench": ("Go Start;Cut;Record;Wait 30;Groups;%(p)s;Reveal Sight;Spawn 68,-129 Tank_PzIV_G*3;Spawn -150,150 Tank_PzIV_G*3;Wait 10;Units;Army;"
               "Wait 20;%(p)s;Wait 20;%(p)s;Disband;Wait 60;Groups;%(p)s;Wait 30;Groups;%(p)s" % {"p": "Exec getall CapsuleComponent RelativeLocation"},
               [r"g_raft", r"g_senat"], [r"post_off_nav"]),
    "sight_card": (SIGHT % ("", ""), [r"sight units_of=player", r"aim player=1", r"sight watch over"], []),
    "nav": ("".join("Go %s;Cut;Nav;Wait 10;Nav;Wait 20;Nav;Wait 30;Nav;Wait 60;Nav;Wait 60;Nav;" % c for c in ("Start", "TwoRaids")), [r"\[Nav\] t="], []),
    "normal_a": (normal("Go GateFight", ("Brewery", "Power"), "rad_saxon", "g_gate dz_breach vault"),
                 [r"battery ammo=0", r"event Breached", r"event Won"], []),
    "normal_b": (normal("Go SecondWay;Kill Brewery", ("Power", "OldTown"), "pocket_oldtown", "dz_breach_2 vault"),
                 [r"battery ammo=0", r"event Breached", r"event Won"], []),
    "fair_b": (FAIR % ("SecondWay", "pocket_oldtown", "dz_breach_2 vault"), [r"event Breached", r"event Won"], []),
    # What the ground near the headquarters brings: four radixite harvesters are measured, then two on metal join.
    "economy": ("Go LandingHeld;Cut;Disband;Reveal Sight;Reinforce GateFight hq 4;Bank Empty;Spawn hq Tank_PzI_Harvester*4;Wait 5;Harvest 1;" + "Wait 60;Cut;Bank Empty;" * 12 + "Army;Quit",
                [r"harvesters on radixite=3 on metal=1", r"Bank Empty\] radixite=[1-9]\d* metal=[1-9]\d* .*ground: radixite=(?!15927)"], [r"event Lost"]),
    # Does the guard of four hold the headquarters against the late division? Junction whole, then blown.
    "hold": ("Go LateDivision;Cut;Record;Reveal Sight;Reinforce GateFight hq 4;" + "Wait 30;State;" * 9 + "Units;Groups",
             [r"event LateDivisionEnters"], [r"event Lost"]),
    # What a player with 5 + 1 harvesters has at home by then (army.py), and nothing else: a campaign deck gives no start units. The checkpoint's
    # army goes too, it stands at the gate and never meets the division. The wait lets the test profile's own four units arrive before they go.
    "hold_guard": ("Go LateDivision;Cut;Record;Reveal Sight;Wait 13;Disband;Spawn hq " + GUARD + ";Wait 3;Army;" + "Wait 30;State;" * 12 + "Units;Groups",
                   [r"event LateDivisionEnters"], [r"event Lost"]),
    "hold_blown": ("Go LateDivision;Cut;Record;Reveal Sight;Blow RailJunction;Reinforce GateFight hq 4;" + "Wait 30;State;" * 12 + "Units;Groups",
                   [r"event LateDivisionEnters"], [r"event Lost"]),
    # The first five minutes of a normal game with nobody near the pockets: resting defenders, then the same without the rest.
    "poles_rest": ("Go Start;Cut;Reveal;Wait 15;Poles;Wait 100;Poles;Wait 100;Poles;Wait 100;Poles;Groups", [r"script \[Poles\] \S*Brewery awake=0"], [r"poles_awake"]),
    "poles_awake": ("Go Start;Cut;Reveal;Wait 15;Poles Wake;Wait 100;Poles;Wait 100;Poles;Wait 100;Poles;Groups", [r"poles_awake pocket=\S*Brewery"], []),
    # The player arrives: the brewery wakes, the others rest on.
    "poles_near": ("Go LandingHeld;Cut;Reveal;Wait 5;Poles;Reinforce GateFight pocket_brewery 4;Wait 20;Poles;Wait 40;Poles;Groups",
                   [r"poles_awake pocket=\S*Brewery", r"script \[Poles\] .*Power awake=0"], []),
    "win": ("Go SecondWayBreach;Cut;Wait 3;Win;Wait 32;State", [r"event Won", r"result won=1 seed=0\.[89]\d blueprints=16 vaultburnt=0"], []),
    # The dump still stands: the battery falls silent with the victory.
    "win_battery": ("Go SecondWayBreach;Cut;Reveal;Wait 60;Win;Wait 30;State", [r"event Won", r"battery ammo=0 guns=[1-9]"], []),
    # The Old Town has fallen: the film ends after its first shot (4.7 s) and the second line comes by radio.
    "win_fallen": ("Go GateBreach;Cut;Kill OldTown;Wait 4;Cut;Win;Wait 24;State", [r"event Won", r"film Victory", r"Warsaw_Win_\w+_Zawada variant=0 result=played", r"result won=1"], []),
}


def chosen(names):
    return {name: row for name, row in PARTS.items() if not names or name in names}


def count_headquarters(text):
    """The player always has exactly one. Every start of the log counts, also the first one, which belongs to no part."""
    faults, start, began, last, counted = [], None, 0, 0, True
    for line in text.splitlines() + ["end"]:
        stamp = re.match(r"\[[\d.]+-(\d+)\.(\d+)\.(\d+):", line)
        last = sum(int(part) * weight for part, weight in zip(stamp.groups(), (3600, 60, 1))) if stamp else last
        begins = re.search(r"RTS_WARSAW start checkpoint=(\S+)", line)
        if (begins or line == "end") and start and not counted and (last - began) % 86400 > 60:
            faults.append("start %s: nobody counted the headquarters" % start)
        if begins:
            start, began, counted = begins.group(1), last, False
        count = re.search(r"RTS_WARSAW headquarters count=(\d+)", line)
        if count:
            counted = True
            if count.group(1) != "1":
                faults.append("start %s: %s headquarters" % (start, count.group(1)))
    return faults


def main(words):
    if words[:1] == ["script"]:
        print(";".join(row[0] for row in chosen(words[1:]).values()) + ";Quit")
        return 0
    text = open(words[1], encoding="utf-8", errors="replace").read()
    lines = [re.sub(r"EWarsaw\w+::", "", line.split("RTS_WARSAW", 1)[1].strip()) for line in text.splitlines() if "RTS_WARSAW" in line]
    # Every part starts with its own Go, so the starts in the log follow the order of the parts.
    pieces, current = [], []
    for line in lines:
        if line.startswith("start checkpoint="):
            pieces.append([])
        if pieces:
            pieces[-1].append(line)
    wanted, bad = chosen(words[2:]), 0
    # The first start of a game belongs to no part: the script leaves it at once.
    pieces = [piece for piece in pieces if "checkpoint=None" not in piece[0]]
    if len(wanted) == 1 and pieces:
        # One part alone may go to several checkpoints: all of them belong to it.
        pieces = [sum(pieces, [])]
    for index, (name, (script, must, never)) in enumerate(wanted.items()):
        piece = pieces[index] if index < len(pieces) else []
        gone = ["missing: " + rule for rule in must if not any(re.search(rule, line) for line in piece) and not (len(wanted) == 1 and re.search(rule, text))]
        gone += ["unwanted: " + rule for rule in never if any(re.search(rule, line) for line in piece)]
        checkpoint = (re.search(r"Go (\w+)", script) or re.search(r"(None)", "None")).group(1)
        if piece and "start checkpoint=" + checkpoint not in piece[0]:
            gone.append("log piece belongs to " + piece[0])
        bad += bool(gone)
        print("%-9s %s" % (name, "ok" if not gone else "; ".join(gone)))
    print("play: %d of %d parts ok" % (len(wanted) - bad, len(wanted)))
    faults = count_headquarters(text)
    print("headquarters: " + ("always one" if not faults else "; ".join(faults)))
    return 1 if bad or faults else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
