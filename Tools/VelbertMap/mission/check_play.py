"""Plays the mechanisms of the mission one by one in headless games and looks for the log lines each must leave.

    python check_play.py script [part...]              prints the script for game.sh
    python check_play.py read <game log> [part...]     one line per part, exit code 1 when something is missing

A row: name, script (starts with Go), lines that must come (regular expressions), lines that must not come.
"""
import re
import sys

S = r"script \[State\].*"
ARMY = "Tank_PzIV_H*4 Tank_Stug*2 Tank_Wespe Squad_Ger_PanzerGrenadiere*2 Squad_Ger_LMGSquad*2"


def lie(number, point):
    """One lie as a player does it, with nothing set by hand: halls, light, two reports with a real salvo each, the attack, then waiting."""
    raise_all = "".join("Dummy %d %d;" % (number, hall) for hall in (2, 3))
    after = "stage=Lie%d" % (number + 1) if number < 3 else "stage=GoHome"
    salvo = "Fly %d;Wait 60;Cut;State;" % (number + 1)
    return ("Cut;Bank;%sPress lie;March %s;Wait 5;" % (raise_all, point) + salvo + "Wait 20;" + salvo + "Units;Groups;Until %s 420;Units;Groups;" % after)


# The garrison first; then the squads get the order that a click on the bunker gives. A second order, when the first men fell on the way.
TAKE_BUNKER = "March control;Wait 80;Capture control;Until stage=Lie1 90;Capture control;Until stage=Lie1 240;"


# What every playthrough must show on its way through the lies, and what it must never show.
WAY = [r"event SalvoFired .*place=Lie1", r"event SalvoFired .*place=Lie2", r"event SalvoFired .*place=Lie3", r"event DummyLost", r"event AttackDeparts",
       r"event GunsReady", r"truck arrived", r"event LieFallen .*n=2|event LieFallen .*place=Lie3"]
BAD = [r"RTS_FELL_OUT_OF_WORLD \S+ put back", r"has no way to its end", r"column_lifted", r"stuck, removed", r"cannot be reached", r"command Conviction", r"command Finish"]


# Console help in a playthrough that stands for something a player does or sees:
#   Reveal      the fog of war does not start without a graphics card, so both armies would stay blind
#   Reinforce   units that a player trains in the ten minutes of a stage; nobody works the training menus here. The number is the size of the
#               force that the checkpoint of that stage expects
# Everything else is a button of the plate, a click in a menu or an order: Deploy, March, Capture, Press, Train, Unfold, Harvest, Column Order (the
# right click on the first vehicle of the column; nobody fires at it before). These words may not appear:
PLAYED = [r"script \[(Column Attack|Spawn|Disband|Dummy|Lie|Fly|Site|Guns Kill|Garrison|Attack|Truck|Skip|Speed|Basket|Bridge|Blackout)\b"]
OPENING = "Go Start;Cut;Wait 30;Reveal;Force 60;Army;Deploy;Wait 5;Press blackout;" + TAKE_BUNKER.replace("Wait 80", "Wait 100")


def played(number):
    """One lie with the buttons of the plate; the planes come by their own clock, about every 100 seconds."""
    after = "stage=Lie%d" % (number + 1) if number < 3 else "stage=GoHome"
    more = "Reinforce Lie%dAttack lie_%d;Wait 12;Force 60;" % (number, number) if number > 1 else ""
    return ("Cut;Bank;Press dummy;Wait 1;Press dummy;Wait 1;Press lie;%sMarch lie_%d;Wait 100;Army;Groups;March lie_%d;Until %s 500;Cut;Army;Groups;"
            % (more, number, number, after))


BARRACKS = "Nomadic_GerBarracks"
SQUADS = "Train Squad_Ger_JagerTruppKar98k 2;Train Squad_Ger_SteelFistAssaultSquad 2;"
# From the first second without any gift: harvesters, then the barracks outside the dark zone, then squads as long as the money lasts.
EARN_OPENING = ("Go Start;Cut;Wait 30;Reveal;Force 60;Army;Bank;Deploy;Wait 12;Trainers Menu;Train Tank_PzI_Harvester;Train Tank_PzI_Harvester;Lamp 15;"
                "March control;Wait 28;Bank;Harvest Radixite;Train Tank_PzI_Harvester;Train %s;Wait 60;Harvest Radixite;Trainers;" % BARRACKS
                + "March control;Wait 80;Capture control;Until stage=Lie1 60;"
                # Two men must arrive. When too few lived through the fight, a player sends the next squads of the barracks; Until ends at once when it is done.
                + ("Harvest Radixite;Unfold %s -230,-215;" % BARRACKS + SQUADS + "Capture control;Until stage=Lie1 25;") * 14)


def earn(point, rounds, past=None):
    """20 seconds of a player's work, so many times: idle harvesters go on, the barracks unfolds when its truck is there, two squads wait in its queue."""
    out = ""
    for turn in range(1, rounds + 1):
        work = "Wait 20;State;Harvest Radixite;Unfold %s -230,-215;" % BARRACKS + SQUADS
        work += "March %s;" % point if turn % 3 == 0 else ""
        work += "Bank;Trainers;Army;" if turn % 5 == 0 else ""
        # A player stops when the lie has fallen. (Lost run of 29 December, 19:12: the work of lie 3 went on under the column, with the lamps on after each plane.)
        out += ("Past %s %d;" % (past, work.count(";")) if past else "") + work
    return out


# Where an army guards a lie: on the attack road at the top of the ramp, 52 to 56 m from the middle. In the ring itself the howitzers hit it, and the
# player is told so. (In the run of 29 December, 07:16, forty units stood in the ring of lie 3 and most of them were gone after one salvo and one attack.)
GUARD = {1: "52,-104", 2: "98,120", 3: "162,320"}


# While the column is on the map the valley stays dark, as the plate says. With "Lamp 15" the light came back after the plane and the column found three clues.
STAY_DARK = "Lamp 900;"
# The way home from the third hill IS the road of the column, and it climbs that hill: "March hq" at the announcement led the army into its sight (29 December).
# The hill is wide to the south: 65 m aside is out of the strip.
# Five seconds pass before a player sees the strip and gives the order.
# Units at the workshop and the barracks stay: their way to the hill is the road of the column (lost run of 29 December, a new Panther on ramp r3).
STEP_ASIDE = "Wait 5;March 95,325 Guard;"


def earned(number):
    after = "stage=Lie%d" % (number + 1) if number < 3 else "stage=GoHome"
    return ("Cut;Save 300 100;Press dummy;Wait 1;Press dummy;Wait 1;Press lie;March %s;" % GUARD[number] + earn(GUARD[number], 16, after)
            + "Until %s 400;Cut;Army;Groups;" % after)


PARTS = {
    # The clock stands still while the opening film runs.
    "film": ("Go Start;State;Wait 6;State;Cut;Wait 5;State", [r"film Opening", S + r"clock=[4-9]\b"], []),
    # The plate stands in the tactical map; nothing of the mission is over the battlefield.
    "plate": ("Go Lie1;Cut;Wait 3;Plate;Map;Wait 1;Plate;Press lie;Wait 1;Press dummy;Press blackout;Wait 5;Plate;Map;Wait 1;Plate;State",
              [r"button=\d done=1", S + r"dark=1", S + r"lie1=lit"], []),
    "blackout": ("Go FirstPlane;Cut;Blackout;Wait 5;Production;State;Blackout Off;Wait 5;Production;State", [r"event BlackoutChanged", S + r"dark=1", S + r"dark=0"], []),
    # A lit workshop is reported, shelled, and a mill can be lost to real shells.
    "workshop_hit": ("Go FirstPlane;Cut;Blackout Off;Fly 1;Wait 20;State;Wait 40;State", [r"event PlaceReported .*place=Workshop", r"event SalvoAimed .*place=Workshop", r"event SalvoFired .*n=6"], []),
    "dark": ("Go FirstPlane;Cut;Blackout;Wait 5;Fly 1;Wait 40;State", [r"event FlightOver"], [r"event PlaceReported", r"event SalvoFired"]),
    # The brighter place draws the guns.
    "choice": ("Go Lie1Salvo;Cut;Wait 75;State", [r"event PlaceReported .*place=Lie1", r"event SalvoFired .*place=Lie1"], [r"event SalvoFired .*place=Workshop"]),
    "fall": ("Go Lie1Falls;Cut;Conviction 100;Wait 2;State;Wait 16;Cut;Wait 40;Guns;State;Speed 4;Wait 40;Guns;State",
             [r"event LieFallen .*n=0", r"film LieFalls1", r"event GunsLeave", r"event GunsReady", S + r"stage=Lie2"], []),
    "attack": ("Go Lie1Attack;Cut;Wait 20;Units;Groups;Wait 60;Groups;State", [r"event AttackDeparts", r"attack path=attack_1 units=[4-9]"], [r"has no way to its end"]),
    "truck": ("Go AmmoRoad;Cut;Truck;Wait 20;Truck Kill;Wait 3;Fly 1;Wait 45;State", [r"event TruckDeparts", r"event TruckLost"], []),
    "truck_way": ("Go Lie1;Cut;Truck;" + "Wait 15;State;" * 8, [r"event TruckDeparts", r"truck arrived id="], [r"stuck, removed"]),
    "post": ("Go PostFight;Cut;Garrison g_post;Site ObservationPost;Wait 14;State", [r"event SiteDone .*site=ObservationPost", S + r"sites=\S*ObservationPost"], []),
    "bridge": ("Go Bridge;Cut;Wait 14;Bank;Bridge Pay;Wait 9;State", [r"event BridgeMended", S + r"bridge=1"], []),
    # Only for the real map with the real bridge: on flat ground a tank drives round it. The saved navigation is open here and shuts at the
    # start of the game, and it opens again some time after the mending; no order goes out before "Ground" saw the navigation finished.
    "bridge_way": ("Go Bridge;Cut;Disband;Wait 10;Ground 120;Way bridge_side_a bridge_side_b;Spawn bridge_side_a Tank_Tiger;Wait 10;Force 60;March bridge_side_b;Wait 12;Army;"
                   "Disband;Wait 2;Bridge;Wait 5;Ground 120;Way bridge_side_a bridge_side_b;Spawn bridge_side_a Tank_Tiger;Wait 10;Force 60;March bridge_side_b;Wait 40;Army;State",
                   [r"\[Way \S+ \S+\] light=\d\d medium=(-1|\d{3,}) heavy=(-1|\d{3,})", r"\[Way \S+ \S+\] light=\d\d medium=\d\d heavy=\d\d", S + r"bridge=1"], []),
    "basket": ("Go Lie1Basket;Cut;Basket;Wait 2;Fly 2;Wait 60;Cut;State;Wait 40;Cut;State", [r"event PlaceReported .*place=Basket1", r"event SalvoFired .*place=Basket1"], []),
    # A squad of the player stands at the basket when the real salvo tears the canister. No film may hold the controls then; the spoken
    # warning comes at once, the squad leaves two seconds later and lives.
    "basket_squad": ("Go Lie3Falls;Cut;Disband;Wait 2;Spawn basket_3_foot Squad_Ger_LMGSquad;Wait 8;Force 60;Army;Press basket;Fly 4;Until VEL_Demeter_3:2 90;Wait 2;"
                     "March basket_3_away;Wait 25;Army;State",
                     # Seven to nine seconds pass until the growth begins; a squad that is out by then sees the film, one that stands there hears the warning.
                     [r"event SalvoFired .*place=Basket3", r"death_freed ", r"cue name=Velbert_Death_First .*result=played|film DeathLoose3",
                      r"\[Army\] .*Squad_Ger_LMG\S* at V\(X=(1\d|20|21)\d\d\d\.\S+ \S+ \S+ men=[1-9]"], [r"own_units_near=[1-9](?s:.*)film DeathLoose"]),
    # The normal way of a harvester to the third field, measured past the canister of the first basket.
    "harvester_way": ("Go Lie1;Cut;Ground 60;Way hq radixite_3 basket_1", [r"\[Way \S+ \S+ \S+\] light=\d+ .*nearest=([3-9]\d|\d{3,})/([3-9]\d|\d{3,})/([3-9]\d|\d{3,})"], []),
    # The road of the column as a heavy tank drives it: over nb1 and nb2, up hill 3, and down again to the edge of the map.
    "heavy_road": ("Go Lie3Falls;Cut;Speed 0.01;Force 90;Wait 3;Disband;Wait 2;Spawn 250,-124 Tank_KingTiger;Wait 3;Force 60;Turns;March 184,325;"
                   "Wait 280;Army;March 246,350;Wait 100;Army;Turns",
                   [r"\[Army\] Ger_Vehicle_TigerII\S* at V\(X=1[789]\d\d\d\.\d+, Y=3[123]\d\d\d", r"\[Army\] Ger_Vehicle_TigerII\S* at V\(X=2[45]\d\d\d\.\d+, Y=3[3456]\d\d\d"],
                   [r"turns_all moved=\d+ spun=[1-9]"]),
    # Both moves of the howitzers through the lanes of their pads. An ISU-152 is 3.1 m wide: from 45 cm beside the middle on it runs over the heads of the
    # net stakes (0.4 m, no obstacle), and from 3.9 m on it would touch the earth banks (opening 10.9 m). -1 = it did not come through the lane at all.
    "lanes": ("Go Lie1Falls;Cut;Nets;Conviction 100;Wait 18;Cut;Until guns=2/0 260;Guns;State;Go Lie2Falls;Cut;Conviction 100;Wait 18;Cut;Until guns=3/0 260;Guns;State;Nets",
              [r"lane out .*aside_cm=\d", r"lane in .*aside_cm=\d", S + r"guns=2/0 howitzers=3", S + r"guns=3/0 howitzers=3", r"\[Nets\] 0 of 48"],
              [r"lane (in|out) .*aside_cm=(-1|39\d|[4-9]\d\d|\d{4,})\b", r"\[Nets\] [1-9]\d* of", r"put_at_post"]),
    "column": ("Go Column;Cut;Wait 5;Cut;" + "Wait 20;Column;" * 12 + "State",
               [r"column_enters vehicles=6", r"event ColumnEnters", r"column_gone .*too_long=0", r"event Won", r"result won=1 liebroken=0"], [r"event ClueFound", r"column_lifted"]),
    "column_attacked": ("Go Column;Cut;Wait 5;Cut;Wait 20;Column Attack;Wait 8;Cut;State", [r"column_attacked", r"event LieBroken", S + r"stage=HoldWorkshop"], []),
    "last_clue": ("Go LastClue;Cut;Column Clue;Wait 6;Cut;State", [r"event LieBroken", S + r"stage=HoldWorkshop"], []),
    "guns_dead": ("Go Lie1;Cut;Wait 12;Guns Kill;Wait 6;Cut;State", [r"event LieBroken", r"film LieBreaksGuns", S + r"broken=1"], []),
    "division": ("Go Hold;Cut;Reveal;" + "Wait 30;State;Groups;" * 5, [r"attack path=division_1", r"attack path=division_2"], [r"has no way to its end"]),
    "win_held": ("Go Lie3Falls;Cut;Conviction 100;Wait 6;Cut;State;Skip 60;Wait 6;Cut;Wait 10;Column Exit;Wait 30;Cut;Wait 6;State", [r"event Won", r"result won=1 liebroken=0"], []),
    "win_broken": ("Go HoldLastMinute;Cut;Hold 5;Wait 8;Cut;Wait 10;State", [r"event WorkshopSafe", r"event Won", r"result won=1 liebroken=1 mills=1"], []),
    "lose_mills": ("Go HoldLastMinute;Cut;Shell VEL_Mill_3;Wait 6;Cut;Wait 10;State", [r"event MillLost", r"event Lost", r"result won=0 .*hqlost=0"], []),
    "lose_hq": ("Go Lie1;Cut;Wait 14;Raze;Wait 10;Cut;Wait 10;State", [r"event Lost", r"result won=0 .*hqlost=1"], []),
    # Do all posts lie on ground a unit can stand on, and do the roads let vehicles through?
    "posts": ("Go Start;Cut;Check;Ground 60;Roads;Tight;Wait 40;Groups", [r"\[Check\] checked=\d+ missing=0", r"\[Roads\] 0 of", r"\[Tight\] 0 of"], [r"post_off_nav", r"post_missing"]),
    # The two playthroughs from the first second with the units the player really gets. See PLAYED for what a player could not do.
    "held": (OPENING + played(1) + played(2) + played(3) + "March hq;Until stage=Ended 900;Wait 12;State",
             [r"event SiteDone .*site=ControlBunker", *WAY, r"column_enters vehicles=6", r"event Won", r"result won=1 liebroken=0"], [*BAD, *PLAYED]),
    "broken": (OPENING + played(1) + played(2) + played(3) + "March workshop;Until column=1/6 120;Wait 10;Column Order;Until stage=HoldWorkshop 90;March workshop;"
               "Until stage=Ended 900;Wait 12;Groups;State",
               [r"event SiteDone .*site=ControlBunker", *WAY, r"event LieBroken", r"attack path=division_1", r"event WorkshopSafe", r"result won=1 liebroken=1"],
               [*BAD, *PLAYED]),
    # The camera after the opening, seen to its end and skipped by the player: over the headquarters, looking north, then held by the box.
    # The end film looks 16 cm inside the border; scrolling stops at the box (x 30000), not at the fog (x 37500). Needs a map with VEL_CameraBounds.
    "camera": ("Go Start;Wait 75;Camera;Scroll north;Scroll south;Go Start;Wait 4;HoldSpace;Wait 4;Camera;Go Lie3Falls;Cut;Wait 2;Scroll north;Film VictoryHeld;Wait 2;Camera;Wait 14;Camera",
               [r"camera film=None before=Opening ", r"\[HoldSpace\] films=1",
                r"camera home camera=-2[01]\d\d\d,-(29|30|31)\d\d\d,\S+ yaw=0 arm=\d+ inside=1", r"\[Scroll north\] camera=(29[5-9]\d\d|30000),\S+ yaw=0 .*limited=1",
                r"\[Scroll south\] camera=-(29[5-9]\d\d|30000),\S+ yaw=0 .*limited=1", r"\[Camera\] camera=\d+,(30[1-9]\d\d|3[1-5]\d\d\d),\S+ .*limited=0"],
               [r"\[Camera\] camera=none", r"has no limit"]),
    # The workshop gives a tank: it comes from behind the goods shed, through the lane, out to the high road, and stops there.
    "repair": ("Go FirstPlane;Cut;Reveal;Disband;Repair;Repair 900;Wait 6;Army;Wait 60;Army;Repair 900;Wait 4;Repair 900;Wait 70;Army;Blackout;Wait 5;Repair;State",
               [r"event TankRepaired .*n=1", r"repair tank=1 unit=\S+ orders=5 refused=0", r"repair tank=3 unit=", r"\[Army\] .*at V\(X=-14[12]\d\d\.\S+ Y=-(29|30)\d\d\d",
                r"\[Repair\] tanks=3 .*rate=0\.0"], []),
    # The held playthrough with units that harvesters paid for and a barracks trained. Only on the real map: the flat one has no fields.
    "earned": (EARN_OPENING + earned(1) + earned(2) + earned(3) + STAY_DARK + STEP_ASIDE + "Until stage=Ended 900;Wait 12;State;Army;Repair",
               [r"event SiteDone .*site=ControlBunker", *WAY, r"script \[Train Squad_Ger_\w+ 2\] queued", r"event Won", r"result won=1 liebroken=0"],
               [*BAD, *PLAYED, r"script \[Reinforce"]),
    # The same way to the third lie; then the player attacks the column with a right click and holds the workshop with what is left.
    "earned_broken": (EARN_OPENING + earned(1) + earned(2) + earned(3) + STAY_DARK + "March workshop;Until column=1/6 180;Wait 10;Column Order;Until stage=HoldWorkshop 90;"
                      "March workshop;" + earn("workshop", 6) + "Until stage=Ended 900;Wait 12;Groups;State;Army;Repair",
                      [r"event SiteDone .*site=ControlBunker", *WAY, r"\[Column Order\] [1-9]\d* units attack", r"event LieBroken", r"attack path=division_1", r"event WorkshopSafe",
                       r"result won=1 liebroken=1"],
                      [*BAD, *PLAYED, r"script \[Reinforce"]),
    # One order in the menu of the headquarters: paid while it trains, refused when another doctrine owns the unit, and in the dark it stays in the queue
    # (the flag alone proves nothing: on 29 December a squad was finished 14 s after the lamps went out).
    "train": ("Go Start;Cut;Wait 30;Reveal;Force 60;Deploy;Wait 12;Trainers Menu;Train Tank_PzIV_G;Train Tank_PzI_Harvester;Wait 20;Bank;Army;Harvest Radixite;Press blackout;"
              "Wait 6;Train Squad_Ger_Scavengers;Wait 25;Trainers;Bank;Wait 60;Bank",
              [r"\[Train Tank_PzIV_G\] refused", r"\[Train Tank_PzI_Harvester\] queued", r"\[Bank\] radixite=300 ", r"harvesters idle=1 sent=1", r"\[Trainers\] .*standing_still=1 queue=Squad_Ger_Scavengers\*1 "], []),
    # The army stands on the third hill when the column is announced and steps aside there; the lie holds. No attack, four minutes.
    "step_aside": ("Go Lie3Falls;Cut;Speed 0.01;Force 90;Reveal;March 162,320;Wait 45;Speed 1;Conviction 100;Until stage=GoHome 60;Cut;" + STAY_DARK + STEP_ASIDE
                   + "Wait 40;Army;Until stage=Ended 900;Wait 12;State;Army", [r"strip shown=1 left=[3-6]\d", r"column_enters vehicles=6", r"event Won", r"result won=1 liebroken=0"], [r"column_sees"]),
    # One squad was forgotten on the road. The first clue is told and marked; whoever then moves it away keeps the lie.
    "forgotten_squad": ("Go Column;Cut;Reveal;Force 60;Disband;Lamp 900;Spawn 206,110 Squad_Ger_JagerTruppKar98k;Force 60;Cut;Until clues=1 180;Wait 5;March 145,118;Wait 12;Army;"
                        "Until stage=Ended 900;Wait 12;State",
                        [r"column_sees unit=", r"event ClueFound .*clue=UnitSeen n=1", r"event Won", r"result won=1 liebroken=0"], [r"event ClueFound .*n=[23]"]),
    # A squad that nobody ever moves, beside the place where the column waits for its first vehicle (seen_time.py: up to 125 s in sight there).
    "never_moved": ("Go Column;Cut;Reveal;Force 60;Disband;Lamp 900;Spawn 224,266 Squad_Ger_JagerTruppKar98k;Force 60;Cut;Until clues=1 180;Until clues=2 60;"
                    "Until stage=HoldWorkshop 60;Cut;Army;State",
                    [r"column_sees unit=", r"event ClueFound .*clue=UnitSeen n=1", r"event ClueFound .*clue=UnitSeen n=2", r"event ClueFound .*clue=UnitSeen n=3",
                     r"event LieBroken", S + r"stage=HoldWorkshop"], [r"column_attacked", r"event ClueFound .*clue=(WorkshopLit|WorkshopReported|Attacked) n="]),
    # One squad on stair s2 of lie 2 while the toy train is parked, and another while it runs over the trestle above the stair.
    "stair": ("Go GunsMove;Cut;Disband;Reveal;Attack Clear;Wait 2;Spawn 25,42 Squad_Ger_JagerTruppKar98k;Force 60;Army;March 85,45;Wait 45;Army;Attack Clear;Disband;Wait 2;"
              "Lie 2;Wait 12;Spawn 25,42 Squad_Ger_JagerTruppKar98k;Force 60;Army;March 85,45;Wait 45;Army;March 25,42;Wait 45;Army;State",
              [r"\[Army\] Squad_Ger_Jager\S* at V\(X=2\d\d\d\.", r"\[Army\] Squad_Ger_Jager\S* at V\(X=8[2-8]\d\d\.\d+, Y=4\d\d\d\.\d+, Z=9\d\d"], []),
    # A real attack order on the column by a few tanks breaks the lie.
    "column_order": ("Go Column;Cut;Reveal;Disband;Spawn 246,120 Tank_PzIV_H*2;Force 60;Wait 5;Cut;Until column=1/6 90;Column Order;Until stage=HoldWorkshop 240;Cut;State",
                     [r"\[Column Order\] [1-9]\d* units attack", r"column_attacked", r"event LieBroken", S + r"stage=HoldWorkshop"], []),
    # Three tanks behind place 3 fight its howitzers while the column stands on the road beyond them: their shells fly 91 m, past the guns and over the road.
    # On top a hit of 5000 falls on each vehicle. Nobody has an order to attack the column: the lie holds and all six drive home unhurt (lost run of
    # 29 December: a stray shell broke the lie). The tanks stand more than 45 m from the road, so the column does not see them.
    "column_duel": ("Go Column;Cut;Reveal;Force 60;Disband;Lamp 900;Spawn 300,250 Tank_PzIV_H*3;Force 60;Cut;Exec py V:/RR_Velbert/mission/tools/shot.py;Until column=1/6 90;"
                    "Army;Guns;Wait 50;Army;Guns;Column;Exec py V:/RR_Velbert/mission/tools/stray.py;Until stage=Ended 400;Wait 12;Guns;Army;State",
                    [r"shot shell", r"stray Rus_ArmoredCar_ZilAmmo\S* .*health (\d+\.\d) to \1 of \1", r"column_left unit=Rus_ArmoredCar_ZilAmmo", r"event Won", r"result won=1 liebroken=0"],
                    [r"column_attacked", r"column_harmless=0", r"event ClueFound"]),
    # Fire at the ground under the column, and a commander's strike on its road, are the player's own acts: they hurt it and break the lie.
    # Both wait until the column stands still; nobody of the player is near enough to be seen, so only the hit itself can break the lie.
    "column_ground": ("Go Column;Cut;Reveal;Disband;Lamp 900;Spawn 280,150 Tank_PzIV_H*2;Force 60;Wait 5;Cut;Until column=1/6 90;Wait 65;Column;Column Ground;Until stage=HoldWorkshop 60;Cut;State",
                      [r"\[Column Ground\] [1-9]\d* units fire", r"column_harmless=0", r"column_attacked", r"event LieBroken", S + r"stage=HoldWorkshop"], [r"event ClueFound .*clue=WorkshopLit"]),
    "column_strike": ("Go Column;Cut;Reveal;Disband;Lamp 900;Strike;Bank;Until column=1/6 90;Wait 65;Column;Strike column GA_LargeBarrage;Until stage=HoldWorkshop 90;Cut;State",
                      [r"strike at V", r"column_harmless=0", r"column_attacked", r"event LieBroken", S + r"stage=HoldWorkshop"], [r"event ClueFound .*clue=(UnitSeen|WorkshopLit)"]),
    # "held" and "broken" from the first lie on.
    "held_late": ("Go Lie1;Cut;Wait 14;Disband;Reveal;Spawn control " + ARMY + ";Wait 12;Force 90;" + lie(1, "lie_1") + lie(2, "lie_2") + lie(3, "lie_3")
                  + "March hq;Until stage=Ended 900;Wait 12;State",
                  [*WAY, r"column_enters vehicles=6", r"event Won", r"result won=1 liebroken=0"], BAD),
    "broken_late": ("Go Lie1;Cut;Wait 14;Disband;Reveal;Spawn control " + ARMY + ";Wait 12;Force 90;" + lie(1, "lie_1") + lie(2, "lie_2") + lie(3, "lie_3")
                    + "March workshop;Until column=1/6 120;Wait 10;Column Attack;Until stage=HoldWorkshop 60;Spawn workshop " + ARMY
                    + ";Force 90;Until stage=Ended 900;Wait 12;Groups;State",
                    [*WAY, r"event LieBroken", r"attack path=division_1", r"event WorkshopSafe", r"result won=1 liebroken=1"], BAD),
    # Nobody fights: the guns are shot, the lie breaks, and the division finds nobody. The group for the headquarters is there first (175 s), the one for the yard 75 s later.
    "defeat": ("Go Lie1;Cut;Wait 14;Disband;Reveal;Guns Kill;Until stage=HoldWorkshop 30;" + "Wait 30;Cut;State;Groups;" * 13,
               [r"event LieBroken", r"attack path=division_1", r"event Lost", r"result won=0 .*(mills=0|hqlost=1)"],
               [r"command Shell", r"has no way to its end"]),
}


def chosen(names):
    return {name: row for name, row in PARTS.items() if name in names or (not names and name not in ("bridge_way", "harvester_way", "heavy_road", "held_late", "broken_late", "earned", "earned_broken", "train", "column_order", "camera", "repair", "step_aside", "forgotten_squad", "never_moved", "stair", "column_duel", "column_ground", "column_strike"))}


def count_headquarters(text):
    """The player always has exactly one. Every start of the log counts, also the first one, which belongs to no part."""
    faults, start, began, last, counted = [], None, 0, 0, True
    for line in text.splitlines() + ["end"]:
        stamp = re.match(r"\[[\d.]+-(\d+)\.(\d+)\.(\d+):", line)
        last = sum(int(part) * weight for part, weight in zip(stamp.groups(), (3600, 60, 1))) if stamp else last
        begins = re.search(r"RTS_VELBERT start checkpoint=(\S+)", line)
        if (begins or line == "end") and start and not counted and (last - began) % 86400 > 60:
            faults.append("start %s: nobody counted the headquarters" % start)
        if begins:
            start, began, counted = begins.group(1), last, False
        count = re.search(r"RTS_VELBERT headquarters count=(\d+)", line)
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
    lines = [re.sub(r"EVelbert\w+::", "", line.split("RTS_VELBERT", 1)[1].strip()) for line in text.splitlines() if "RTS_VELBERT" in line]
    # Every part starts with its own Go, so the starts in the log follow the order of the parts.
    pieces, current = [], []
    for line in lines:
        if line.startswith("start checkpoint="):
            pieces.append([])
        if pieces:
            pieces[-1].append(line)
    wanted, bad = chosen(words[2:]), 0
    orders = [line for line in lines if line.startswith("orders sent=")]
    if orders:
        print("ORDERS " + orders[-1])
        bad += "whole=1" not in orders[-1]
    # The first start of a game belongs to no part: the script leaves it at once.
    pieces = [piece for piece in pieces if "checkpoint=None" not in piece[0]]
    if len(wanted) == 1 and pieces:
        # One part alone may go to several checkpoints: all of them belong to it.
        pieces = [sum(pieces, [])]
    used = 0
    for name, (script, must, never) in wanted.items():
        starts = 1 if len(wanted) == 1 else len(re.findall(r"(?:^|;)Go ", script))
        piece, used = sum(pieces[used:used + starts], []), used + starts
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
