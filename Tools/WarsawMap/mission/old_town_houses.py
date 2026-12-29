"""The two rebuilt low houses of the Old Town (WAR_POC_OT_E2 and E3) from above, before and after a shell. Prints the script for shots_last.sh.

The camera has no word of its own for a steep view, so the films in memory are replaced by two views; nothing is saved, and the next
films of that run would be missing: use it after the last film. Run inside the editor (job.sh py:) it checks that the text is understood."""
import math
import sys


def view(name, pitch, arm, focus, yaw=-90):
    return ("(%s,(Shots=((FocusStart=%s,FocusEnd=%s,YawStart=%g,YawEnd=%g,PitchStart=%g,PitchEnd=%g,ArmLengthStart=%g,ArmLengthEnd=%g,"
            "Seconds=40,BlendInSeconds=0,RevealRadius=9000)),Settings=(bShowLetterbox=False)))" % (name, focus, focus, yaw, yaw, pitch, pitch, arm, arm))


# The arm looks 70 degrees down, a shot's pitch is added; 90 degrees of view, so the width is twice the arm at the height of the focus.
# The film camera takes no notice of Z: its arm starts at height 0 (v4lastb, 2026-12-26: the camera stood in the Old Town houses, 12 m up).
def above(name, pitch, height, x, y, ground, yaw=-90):
    """Looks at the ground point (x, y, ground) from <height> cm above it."""
    down = math.radians(70 - pitch)
    arm = (ground + height) / math.sin(down)
    shift = ground / math.tan(down)
    focus = "(X=%d,Y=%d,Z=0)" % (x + shift * math.cos(math.radians(yaw)), y + shift * math.sin(math.radians(yaw)))
    return view(name, pitch, arm, focus, yaw)


TOP = above("HousesTop", -10, 1750, 8100, -9900, 1200)
SIDE = above("HousesSide", 25, 1100, 8400, -9550, 1300)
# Ten tanks before the closed gate: the first shells of the battery come down some 49 s after they were set down (sight_card).
RING = above("Ring", 0, 3000, 26600, -18800, 1250, 0)
# The new Paris ruins between our houses (26 December): a low party wall, and both kinds of heap beside our own rubble in Praga.
WALL = "(X=2674,Y=30488,Z=250)"
PARIS = {"WallFar": view("WallFar", 0, 3000, WALL), "WallNear": view("WallNear", 25, 950, WALL), "WallBack": view("WallBack", 25, 950, WALL, 90),
         "Heaps": view("Heaps", 0, 2600, "(X=-12500,Y=28800,Z=50)")}
FILMS = "setnopec WarsawFilms Films (%s)" % ",".join([TOP, SIDE] + list(PARIS.values()))
# A growth of the Purple Death on the road to the Brewery. "Spill 60" lays its grain on the way of the first truck, in two earlier runs at
# (-6212,-15144) and (-6653,-16551); this view holds both. It ripens for 12 s, is grown some 13 s later and dries up about 65 s after the spill.
GROWTH = view("Growth", 0, 3400, "(X=-6430,Y=-15850,Z=1190)", 0).replace("Seconds=40", "Seconds=150")
GROWTH_WORDS = ["Go LandingHeld", "Exec scalability 3", "Cut", "Wait 8", "Spill 60", "Wait 18", "Exec setnopec WarsawFilms Films (%s)" % GROWTH, "Film Growth"]
# Seconds between the pictures: growing, grown twice, then every few seconds until it is dry. The truck waits at its edge.
GROWTH_STEPS = [4, 10, 8, 14, 8, 6, 6, 8]
# A 75 mm shell from outside into the solid part of the long wall of E3. Walls further away than the hole is wide stay untouched.
HIT = "ke WallHoleDamageComponent Debug_FireTestHit (X=8300,Y=-9405,Z=1370) (X=0,Y=-1,Z=0) 75"


def again(name):
    """The houses once more with the right camera, then one salvo with its rings."""
    films = "Exec setnopec WarsawFilms Films (%s)" % ",".join([TOP, SIDE, RING])
    words = ["Go GateFight", "Exec scalability 3", "Cut", "Wait 8", films]
    for number, film in enumerate(["HousesTop", "HousesSide"], 1):
        words += ["Film " + film, "Wait 3", "Shot %s_%d_%s" % (name, number, film), "Cut", "Wait 2"]
    words += ["Exec " + HIT, "Wait 6"]
    for number, film in enumerate(["HousesSide", "HousesTop"], 3):
        words += ["Film " + film, "Wait 3", "Shot %s_%d_%s_hit" % (name, number, film), "Cut", "Wait 2"]
    words += ["Record", "Disband", "Spawn 264,-190 Tank_PzIV_G*10", "Wait 16", "State", "Units", "Groups", "Army", "Wait 24", "Film Ring"]
    for number in range(1, 15):
        words += ["Wait 1.5", "Shot %s_shell_%02d" % (name, number)]
    return ";".join(words + ["Army", "Effects", "Cut", "Wait 25", "State", "Units", "Groups", "Army", "Quit"])


def script(name):
    return ";".join(["Exec " + FILMS, "Film HousesTop", "Wait 3", "Shot %s_houses_1_top" % name, "Cut", "Wait 2", "Film HousesSide", "Wait 3",
                     "Shot %s_houses_2_side" % name, "Exec " + HIT, "Wait 6", "Shot %s_houses_3_side_hit" % name, "Cut", "Wait 2",
                     "Film HousesTop", "Wait 3", "Shot %s_houses_4_top_hit" % name, "Cut", "Wait 2"]
                    + [word for film in PARIS for word in ("Film " + film, "Wait 3", "Shot %s_paris_%s" % (name, film), "Cut", "Wait 2")]
                    + GROWTH_WORDS + [word for index, wait in enumerate(GROWTH_STEPS, 1)
                                      for word in ("Wait %d" % wait, "Shot %s_growth_%d" % (name, index))] + ["Cut", "Look truck", "Wait 2", "Shot %s_growth_truck" % name])


def check():
    import unreal
    asset = unreal.load_asset("/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/DA_Warschau_Films")
    unreal.log("HOUSES before %d films" % len(asset.get_editor_property("films")))
    unreal.SystemLibrary.execute_console_command(None, FILMS)
    films = asset.get_editor_property("films")
    for name in films:
        shot = films[name].get_editor_property("shots")[0]
        unreal.log("HOUSES after %s %s" % (name, shot.export_text()[:300]))


if sys.argv[1:2] == ["again"]:
    print(again(sys.argv[2]))
elif len(sys.argv) > 1:
    print(script(sys.argv[1]))
else:
    check()
