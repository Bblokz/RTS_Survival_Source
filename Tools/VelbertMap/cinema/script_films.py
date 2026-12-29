"""The films of Ger_Velbert: cameras, texts and timed events. Edit here, then run build_cinema.py.

A point is (x north, y east) in cm; its height comes from the layout. cam = ((yaw, pitch, arm) at the start, the same at the end).
pitch is added to the pawn's 70 degrees down: 25 looks 45 degrees down. line = name of a film line in script_lines.py.
The last shot of every film ends within 45 degrees of yaw 0 (north): the player looks north on this map, and the camera eases back to that view.
events: what the mission does at a second of the film, or at ("end of shot", n). skip = what must be true when the player skips.
stand_ins: boxes that only preview.py draws, for things that are not in the layout.
"""
LAMP = (400, -21600)


def shot(focus, cam, sees, moves, sound, music="Goes on.", line=None, delay=0.4, seconds=2.5, blend=0.0, title="", sub="", reveal=20000,
         subject=("*",), light=""):
    return dict(focus=focus, cam=cam, sees=sees, moves=moves, sound=sound, music=music, line=line, delay=delay, seconds=seconds, blend=blend,
                title=title, sub=sub, reveal=reveal, subject=list(subject), light=light)


FILMS = {}


def film(name, starts, shots, back=1.0, events=(), stand_ins=(), opening=None):
    FILMS[name] = dict(starts=starts, shots=shots, back=back, events=[dict(second=s, do=d, skip=k) for s, d, k in events],
                       stand_ins=list(stand_ins), opening=opening)


def column(points):
    return [("truck", x, y) for x, y in points]


GUNS_1 = [("gun", 23600, -23200), ("gun", 23950, -21800), ("gun", 23600, -20400)]          # V:/RR_Velbert/guns/pads.json

film("Opening", "Begin play, after Press To Start", [
    shot((LAMP, LAMP), ((20, 26, 2700), (52, 22, 5600)),
         "Black, then one small warm light: a lamp on a pole in an empty field. Nothing else is lit. The camera backs away and up, and the field gets "
         "bigger and emptier.",
         "A plane crosses from the north and does not turn. A red ring appears on the grass around the pole. Then six shells, and the lamp is gone.",
         "Wind, a loose chain on the pole. The plane comes and goes. Two seconds of nothing. Shells.", "None.",
         line="Open_Lamp", delay=4.7, seconds=13.4,
         light="The lamp is the only warm light, about 12 m wide. Moon on the grass, weak. The shells are the first bright thing; after them only the moon is left."),
    shot(((23700, -21500), (23750, -21900)), ((206, 25, 4300), (196, 28, 3600)),
         "Three heavy self-propelled howitzers of Shield from behind (ISU-152), their smoke drifting south. Past the barrels lies the valley, dark.",
         "The barrels run back and the hulls rock on their tracks. A roof hatch opens, an empty case flies out, the hatch shuts.", "Breech blocks and idling diesels, then his radio voice.", "One low held note.",
         line="Open_Magpie", title="Shield howitzers",
         light="Moon from the front right, so the barrels stand dark against pale smoke. A little light from one open hatch."),
    shot(((600, -20600), (-300, -11800)), ((84, 25, 5600), (72, 30, 9000)),
         "The field again, six craters where the pole stood. The camera flies on over the edge of the hill, and there stands a whole steelworks: halls, "
         "chimneys, a gasometer, a railway.",
         "Smoke over the craters. The works does not move at all.", "Earth still falling, wind.", "The note opens into slow strings.",
         line="Open_Works", title="The Rottberg",
         light="Moon from behind the camera, flat on the fronts, so that they look real. No lamp burns in the works."),
    shot(((900, -12500), (300, -9000)), ((52, 26, 5600), (18, 24, 3900)),
         "Low and close past the hall and the gasometer. The walls are canvas on poles and move in the wind. Behind the front there is only grass.",
         "Canvas flaps, a loose sheet of felt lifts and falls.", "Canvas, a rope that knocks on wood.", line="Open_1941", seconds=6.0,
         light="The moon falls across the canvas and shows every fold. No lamp."),
    shot(((-26300, 32700), (-25600, 34500)), ((-34, 26, 4400), (-14, 22, 3700)),
         "The far corner of the map: old bomb craters rim to rim in dead grass, and fins that still stick out of the ground.",
         "Nothing moves except grass.", "Wind only.", "None. The strings stop for this line.", line="Open_Cause", seconds=6.0,
         light="Moon from the left: one side of each crater is black. The coldest and darkest picture of the film, but not below the brightness limit."),
    shot(((-6900, -32600), (-6500, -28800)), ((34, 25, 6200), (20, 27, 6400)),
         "The real thing, and much smaller: three old mills in a narrow valley, nets over the yard, tanks without tracks and turrets.",
         "One welding light behind a curtain, a turret on a crane.", "A trip hammer, slow, under everything.", "The strings come back, low.",
         line="Open_Workshop", title="The workshop",
         light="Mostly moon and nets. A crack of amber at a door, one blue-white welding flicker."),
    shot(((-7800, -5800), (-1800, 6800)), ((26, 24, 4200), (62, 30, 10500)),
         "The concrete bunker on the edge of the hill from its entrance side, light in the open door, two Shield guards on its roof. The camera rises and looks east: behind the first works stands a "
         "second one, and behind that a third.",
         "A guard walks. A searchlight passes over the second hill and finds canvas.", "Boots on concrete, a generator.", "The strings climb.",
         line="Open_Bunker", title="The old switch room",
         light="Two amber lamps of Shield at the bunker. The works behind stay dark; only the searchlight touches them."),
    shot(((-21000, -30000), (-21000, -29500)), ((26, 26, 6400), (0, 24, 5600)),
         "The player's HQ truck in the dark, facing the valley road.", "Engine starts, one shaded headlight.", "The engine.",
         "The mission's own music takes over.", seconds=2.6,
         light="Moon from behind the camera, one shaded headlight on the road."),
], back=1.2,
    events=[(0.0, f"VEL_OpeningLamp to 1: a lamp on a pole, lit, at {LAMP}. Mills dark (VEL_Mill_1..3 state 1), lies dark (state 0).",
             "VEL_OpeningLamp 2 (gone), mills lit (state 0)."),
            (2.2, "A spotter plane crosses over the lamp from north to south, and flies on over the south edge.", "No plane."),
            (6.0, "The usual ring for a target on the ground around the lamp, without seconds.", "No ring."),
            (12.0, "Six shells within 1.6 s inside the ring, the normal effect without damage. First shell: VEL_OpeningLamp to 2, ring gone.",
             "VEL_OpeningLamp 2. Six craters or none, no damage."),
            (13.4, "Muzzle smoke at the three howitzers.", "Nothing."),
            (("end of shot", 6), "Mills lit again (state 0), out of the picture; the player's own switch starts at lit.", "Mills lit (state 0).")],
    stand_ins=[("lamp", *LAMP), ("hq", -21000, -29600)] + GUNS_1, opening=("Velbert", "South edge of the Ruhr", "1976", 4.7))

# One lie after the other falls. The same idea three times, from three sides, each a little further away.
for number, focus, cam, sees in (
        (1, ((-300, -10900), (400, -9800)), ((46, 24, 6200), (14, 28, 8800)), "The first works burns from end to end. The gasometer folds in on itself."),
        (2, ((4300, 10800), (4900, 11800)), ((-38, 24, 6200), (-10, 28, 9000)), "The second works burns. A chimney of planks leans, thinks about it and falls."),
        (3, ((11200, 31500), (10900, 32000)), ((-56, 24, 5600), (-36, 26, 7000)), "The third works burns, the biggest fire of the night. Nothing on the hill stands.")):
    film(f"LieFalls{number}", f"Lie {number} is believed dead (LieFallen)", [
        shot(focus, cam, sees + " The camera backs away until the hill is one fire in a dark land.",
             "The little train leaves its ring and lies down on its side. Sparks go up.", "Canvas and felt burn fast and loud. The spotter on the radio.",
             "One bar of the theme, slow." if number < 3 else "The theme, slow, once through.", line=f"Fall_{number}", delay=1.3, blend=1.0, seconds=7.0,
             title=("The first lie is dead", "The second lie is dead", "The third lie is dead")[number - 1], subject=("*",),
         light="The fire lights the hill and the smoke from below, orange against the blue land. All lamps of the lie go out in the first second.")],
         events=[(0.0, f"VEL_Lie_{number} to 2, every dummy that stands to 3, VEL_Train_{number} to 2, all with effects.", "The same states, instant.")])

film("GunsMove", "The howitzers drive off for the first time (GunsLeave, Number 1), 4 s after LieFalls1 ended", [
    shot(((24900, -18000), (25300, -15400)), ((70, 16, 4400), (38, 10, 4600)),
         "The first gun place empties. Three self-propelled howitzers drive off to the east in a line, along the edge of the plateau, barrels forward.",
         "Tracks throw earth, exhaust smoke, hatches shut one after the other. The emplacements stay behind, open.", "Heavy diesels, tracks on stone.", "A low drum.",
         line="Guns_1", delay=1.0, blend=1.0, title="The guns are moving",
         light="Moon from behind, long shadows ahead of the guns. One shaded lamp on each hull.")],
     events=[(0.0, "The howitzers drive off by themselves, engines already running. VEL_GunPlace_1 to 0.", "The guns drive.")],
     stand_ins=[("gun", 24900, -18600), ("gun", 25300, -16800), ("gun", 25600, -15000)])

film("ColumnArrives", "The inspection column enters the map (ColumnEnters)", [
    shot(((26600, -13400), (25400, -12700)), ((126, 25, 4700), (112, 25, 4900)),
         "Six vehicles come over the plateau with their lamps on, slowly, close together. They are not looking for a fight.",
         "The lamps of the column move over burnt grass. An officer stands in the second car.", "Engines in low gear.", "One held note.",
         delay=0.4, blend=1.0, seconds=3.8, title="The inspection column",
         light="White headlamps, the first ones Shield shows openly. They cross the grass before the vehicles do."),
    shot(((22700, -5800), (21500, 1800)), ((72, 22, 5600), (40, 16, 6400)),
         "The road ahead of them, over the bridge and on to the east, with the strip on the ground that no unit may stand in.",
         "The strip lights up along the road, bridge first, then the bend.", "The engines are behind us now.", "The same note.",
         line="Column_Hold", delay=0.3, title="Hold your fire",
         light="Moon only, and the glow of the strip. The bridge must be readable without lamps.")],
     back=0.8,
     events=[(0.0, "The column drives, lamps on. No player unit fires at it by itself.", "The same."),
             (4.4, "The strip along its road appears, from the north-west to lie 3.", "The strip is there.")],
     stand_ins=column([(28400, -13600), (27700, -13500), (27000, -13300), (26300, -13000), (25600, -12700), (24900, -12400)]))

for kind, starts, line, first in (
        ("Clue", "Three clues, the last one a unit of the player, and the column has stood at the canvas (LieBroken)", "Break_Clue", "Trucks and tanks turn off the road, all at once, to the south-west."),
        ("Seen", "The same before the column has reached the canvas (LieBroken)", "Break_Seen", "Trucks and tanks turn off the road, all at once, to the south-west."),
        ("Light", "Three clues, the last one a light of the workshop (LieBroken)", "Break_Light", "Trucks and tanks turn off the road, all at once, to the south-west."),
        ("Shot", "The player attacked the column (LieBroken)", "Break_Shot", "Trucks and tanks turn off the road, all at once, to the south-west."),
        ("Guns", "The howitzers were destroyed (LieBroken)", "Break_Guns", "Tanks and trucks come over the plateau in one wide line.")):
    film(f"LieBreaks{kind}", starts, [
        shot(((26600, -14600), (25000, -13600)), ((132, 25, 4700), (112, 27, 5800)),
             "The north entry of the map. " + first, "Every lamp on. Behind the first tanks there are more.",
             "Engines, many. His voice, not bored any more.", "Starts: CNCTension/CNCTension_BBM_06_Rush", line=line, delay=0.5, blend=0.8,
             title="He knows",
         light="Many headlamps in dust, white. No fire yet."),
        shot(((-6600, -31500), (-6200, -29000)), ((16, 25, 5600), (4, 27, 6000)),
             "The workshop yard with every lamp on. Nets come down, turrets drop into place, men run.", "Engines start one after the other.",
             "The trip hammer stops.", line="Break_Workshop", delay=0.3, title="Hold the workshop",
         light="Every lamp of the workshop at once, amber. For the first time nobody hides it.")],
         back=0.5,
         events=[(0.0, "The division enters at the north entry.", "The same."),
                 (0.2, "Mills lit (state 0), the clock of six minutes starts when the film ends or is skipped.", "The same.")],
         stand_ins=column([(28600, -15200), (27800, -14600), (27000, -14900), (26600, -13800), (25800, -14100), (25200, -13200)]))

film("VictoryHeld", "The column has left and the lie held (Won)", [
    shot(((23800, 33000), (23750, 34600)), ((108, 16, 4200), (98, 14, 4600)),
         "The last truck of the column drives out over the east edge. Its red tail lamp gets small.", "One soldier on the truck is asleep.",
         "One engine, going away.", "Starts: PostApoOrchestra/PostApoOrchestra_LastofUs_Wav", blend=0.8, seconds=3.2, title="They are going home",
         light="One red tail lamp and the moon."),
    shot(((11000, 32000), (10600, 31400)), ((-54, 26, 6600), (-44, 29, 7600)),
         "The third hill, still burning. Nobody on it.", "The last piece of the gasometer falls in.", "Fire, no voices.", seconds=2.4,
         light="Low red embers, no high flames. Darker than the film of the falling lie."),
    shot(((-4900, -30200), (-5200, -29900)), ((10, 26, 3400), (4, 27, 4700)),
         "The workshop in the dark. The big door of the middle mill opens, and warm light falls across the yard and over the tanks.",
         "The door opens at the start of the shot; the lamps of the yard follow, one by one.", "A bolt, a door on rollers, then the hammer starts again.",
         "The theme, warm.", line="Win_Held", delay=0.3,
         light="Starts with the moon alone. Then a door of amber light, the warmest picture of the mission.")],
     back=0.5,
     events=[(0.0, "Lie 3 burns (state 2). The valley is dark (mills 1) and all evacuation tanks stand ready (VEL_Evacuation 1).", "The same."),
             (5.6, "The door of the middle mill opens, then mills lit (state 0).", "Mills lit.")],
     stand_ins=column([(23800, 35300)]))

film("VictoryHard", "The lie broke, but the workshop held for six minutes (WorkshopSafe, Won)", [
    shot(((-6900, -30800), (-8000, -31600)), ((34, 25, 4600), (52, 26, 5600)),
         "The tanks drive out of the yard under their own power, some without paint, one without a turret.", "They keep coming.",
         "Engines, tracks on stone.", "Starts: TopSecret_WW2Music/wav/Themes/Victory", blend=0.8, seconds=4.0,
         light="Lamps of the workshop from behind the tanks, muzzle flashes far off."),
    shot(((-11600, -31800), (-11800, -31000)), ((58, 25, 5600), (34, 27, 6800)),
         "The column of tanks on the valley road, towards the camera and past it, to the west. Behind it the mills stand empty.", "The last truck stops, somebody jumps on.",
         "Engines, thinner. Guns far behind.", line="Win_Hard", delay=0.4,
         light="Headlamps on the road, the mills behind them already dark.")],
     back=0.5,
     events=[(0.0, "VEL_Evacuation to 2 with movement: the tanks drive out of the yard and west on the valley road.", "VEL_Evacuation 2, instant.")],
     stand_ins=[("tank", -7000, -31000), ("tank", -8600, -31800), ("tank", -10400, -32400), ("tank", -12000, -33000), ("tank", -12700, -35200)])

film("DefeatHQ", "The HQ is destroyed (Lost)", [
    shot(((-21000, -29600), (-20400, -28900)), ((48, 24, 3600), (14, 28, 6800)),
         "The burning HQ, low from the side. The camera backs away until the dark valley behind it is in the picture.",
         "Fire, falling parts. Two trucks leave without lamps.", "One late explosion, then fire and wind.",
         "Starts at 1 s: PostApoOrchestra/PostApoOrchestra_Dystopia_Wav", line="Lose_HQ", delay=1.3, blend=1.0, seconds=8.0, title="HQ destroyed",
         light="The fire is the only light near the camera; the valley behind it is moonlit.")],
     back=0.5, events=[(0.0, "Look at where the HQ stood: move both focus points by the same distance.", "Nothing.")],
     stand_ins=[("hq", -21000, -29600)])

film("DefeatMills", "The third mill is destroyed (Lost)", [
    shot(((-4600, -30000), (-5400, -29600)), ((34, 25, 5200), (8, 29, 8000)),
         "Three burning mills in a row, very bright. The camera backs away. It is the brightest thing on the whole map.",
         "A roof falls in. In the yard stand tanks that nobody will finish.", "Fire, then one long creak of wood.",
         "Starts at 1 s: PostApoOrchestra/PostApoOrchestra_Dystopia_Wav", line="Lose_Mills", delay=1.6, blend=1.0, seconds=8.0,
         title="The workshop is lost",
         light="Three fires. Brighter than any lie was.")],
     back=0.5, events=[(0.0, "VEL_Mill_1..3 at 2.", "The same.")])

for number, focus, cam in ((1, ((22400, -12400), (22100, -12200)), ((44, 22, 3000), (16, 22, 4200))),
                           (2, ((22400, 8200), (22200, 8400)), ((44, 24, 3000), (16, 26, 4300))),
                           (3, ((24600, 30800), (24200, 31000)), ((-40, 22, 3000), (-12, 22, 4200)))):
    film(f"DeathLoose{number}", f"The first canister is torn open, at fire basket {number} (OnDeathFreed, first time in the mission)", [
        shot(focus, cam, "A fresh crater beside the fire basket. In it lies a torn canister, and something wet and black swells out of it.",
             "Hissing vapour, the knot grows and splits. The first briars feel for the ground.", "A thin hiss, then something that sounds like wet rope.",
             "None.", line="Death_First", delay=0.7, blend=0.7, seconds=5.0, title="The Purple Death", reveal=9000,
         light="The basket burns beside it: orange from one side, moon from the other. No purple lamp; the growth is dark and wet.")],
         back=0.7, events=[(0.0, "The film starts with the 10 s warning of the site. The warning and the growth run on during the film.", "The same.")],
         stand_ins=[("canister", *focus[0])])
