"""Every sound section of the Purple Death: what plays today and what is still silent. The board, the checker and the makers read this.

SECTIONS[id] = dict(agent, group, title, about, new, slots, chain)
slot = (id, label, seconds, loop, timing note, original wave or None, borrowed-from text or "", level in dB against the row)
Rows that play today get 5 directions (A-E); silent ones (new=True) get 4 of the 5.
"""
G = "growth/"          # Environment/PurpleDeathGrowth/Sounds
S = {}


def row(key, agent, group, title, about, slots, new=False, chain=None):
    S[key] = dict(agent=agent, group=group, title=title, about=about, new=new, chain=chain,
                  slots=[dict(id=a, label=b, seconds=c, loop=d, timing=e, orig=f, borrowed=g, level=h) for a, b, c, d, e, f, g, h in slots])


NB, HB = 3 / 0.35, 3 / 0.28       # three swells of the nest body, of the mother nest body

# ---------------------------------------------------------------- agent 1: the growth
row("nest_beat", 1, "Growth", "Nest heartbeat", "Heard near every living nest and mother nest. The visible body swells in time with it.", [
    ("nest", "Nest", NB, True, "3 beats, one every 2.857 s, first at 0.00 s; between beats the nest breathes", "S_PurpleDeath_NestBeat", "", 0),
    ("mother", "Mother nest", HB, True, "3 swells of 3.571 s, each a double beat (core beats at 0.00 and 1.786 s of every swell); deeper and larger", "S_PurpleDeath_HeartBeat", "", 1)])
row("nest_warning", 1, "Growth", "Nest warning and burst", "The ground shakes, swells and then a nest tears open. The player must hear that something is coming.", [
    ("warning", "Warning, looping", 9.6, True, "4 ground shocks, one every 2.4 s, first at 0.00 s; must feel like it is building even though it loops", "S_PurpleDeath_Warning", "", 0),
    ("burst", "Nest bursts open", 4.2, False, "hit at 0.00-0.05 s", "S_PurpleDeath_NestBurst", "", 3),
    ("mother_burst", "Mother nest bursts open", 7.0, False, "hit at 0.00-0.05 s, larger, long aftermath", "S_PurpleDeath_HeartBurst", "", 4)], chain=["warning", "burst"])
row("surge", 1, "Growth", "Surge and weak spot", "Surge: the whole cover rushes outwards. Weak spot: the player shot an artery and it bursts (a reward sound).", [
    ("surge", "Surge", 4.6, False, "swells for about 1 s, then rushes outwards and dies away", "S_PurpleDeath_Surge", "", 0),
    ("weakspot", "Weak spot bursts", 2.4, False, "hit at 0.00-0.03 s, satisfying", "S_PurpleDeath_WeakSpot", "", 1)])
row("nest_hit", 1, "Growth", "Nest is hit", "Feedback while the player shoots a nest. Shielded says 'cut the roots first'; wound says 'this works'; the cramps mark half and a quarter of its health.", [
    ("shielded", "Hit, roots take it", 0.62, False, "hit at 0.00 s; dull, frustrated", "S_PD_NestShielded", "", -3),
    ("wound", "Hit, it hurts", 1.25, False, "hit at 0.00 s; clearly different from shielded", "S_PD_NestWound", "", 0),
    ("clench", "Cramp below half", 1.75, False, "blow at 0.00 s, then it strains", "S_PD_NestClench", "", 2),
    ("clench_deep", "Cramp below a quarter", 2.45, False, "blow at 0.00 s, deeper, worse", "S_PD_NestClenchDeep", "", 3)], chain=["shielded", "wound", "clench", "clench_deep"])
row("nest_death", 1, "Growth", "Nest dies", "A victory moment. The body falls in and dries out.", [
    ("nest", "Nest dies", 9.0, False, "starts at once; the last 3 s are drying and crackling", "S_PurpleDeath_NestDeath", "", 0),
    ("mother", "Mother nest dies", 12.0, False, "starts at once; larger, slower, final", "S_PurpleDeath_HeartDeath", "", 1)])
row("cover", 1, "Growth", "Creeping edge and breathing cover", "Quiet beds under everything: the edge creeping on, and the whole carpet breathing.", [
    ("crawl", "Edge creeps on", 10.0, True, "no strong single events, must not get annoying", "S_PurpleDeath_Crawl", "", 0),
    ("breath", "Cover breathes", 16.0, True, "2 slow breaths of 8 s", "S_PD_Breath", "", 0)])
row("calls", 1, "Growth", "Distant calls", "Heard over half the map, now and then: one part of the growth calls, another answers.", [
    ("small", "Small call", 3.3, False, "heard from far, so rounded highs and space", "S_PD_Call_1", "", 0),
    ("middle", "Middle call", 4.4, False, "", "S_PD_Call_2", "", 0),
    ("deep", "Deep answer", 5.8, False, "clearly the answer of something bigger", "S_PD_Call_3", "", 0)], chain=["small", "deep"])
row("cord", 1, "Growth", "Root cord", "Thick cords feed a nest. The player cuts them to make it vulnerable.", [
    ("loop", "Cord pulls, looping", NB, True, "3 pulls, one every 2.857 s, first at 0.00 s", "S_PD_Cord", "", -3),
    ("snap", "Cord snaps", 3.4, False, "snap at 0.00-0.03 s, then the nest groans from about 0.6 s", "S_PD_CordSnap", "", 2)], chain=["loop", "snap"])
row("ruin", 1, "Growth", "Ruins being eaten", "The growth wraps a ruined house, grinds it and pulls it down.", [
    ("wrapped", "Ruin gets wrapped", 3.2, False, "", "S_PD_RuinWrapped", "", -2),
    ("gnaw", "Gnawing, looping", 10.0, True, "stone ground down inside something alive", "S_PD_RuinGnaw", "", -3),
    ("strains", "About to fall", 4.5, False, "strains for 4.0 s and ends in one crack at 4.00 s, when the part falls", "S_PD_RuinStrains", "", 1)], chain=["wrapped", "gnaw", "strains"])
row("vehicle", 1, "Growth", "Vehicles being swallowed", "A tank stuck in the growth. It has to scare the player into driving out.", [
    ("caught", "Caught", 1.8, False, "grabs at 0.00 s", "S_PD_VehicleCaught", "", 0),
    ("climb", "Slime climbs, looping", 10.0, True, "a living mass on steel", "S_PD_VehicleClimb", "", -3),
    ("groan", "Hull groans", 3.4, False, "the armour gives way, at 60 %", "S_PD_VehicleGroan", "", 0),
    ("taken", "Swallowed", 5.2, False, "closes over it, the gulp lands at 4.60 s", "S_PD_VehicleTaken", "", 2),
    ("freed", "Tears loose", 1.6, False, "rips free at 0.00-0.10 s, relief", "S_PD_VehicleFreed", "", 1)], chain=["caught", "climb", "groan", "taken"])
row("planned", 1, "Not in the game yet", "Planned buildings and harvester", "Your picked designs that are not built yet, so their sound can be ready when they are.", [
    ("stomach", "Stomach digests, looping", 8.0, True, "Stomach E: a tongue takes the delivery, six beads of food travel in", None, "", 0),
    ("womb", "Host Womb, looping", 8.0, True, "Host Womb G: captured soldiers and wrecks are remade inside", None, "", 0),
    ("kiln", "Glass Kiln, looping", 8.0, True, "Glass Kiln D: melts and grows black volcanic glass armour", None, "", 0),
    ("knot", "Nerve Knot listens, looping", 8.0, True, "Nerve Knot A: feelers that listen, the brain of the base", None, "", 0),
    ("grazer", "Harvester grazes, looping", 6.0, True, "Harvester C: a slow spiral creature with six chambers that eats crystals and metal", None, "", 0)], new=True)

# ---------------------------------------------------------------- agent 2: spines, Heart, Chimney, alerts
def spine(key, title, about, d):
    order = [("windup", "Winds up"), ("lead", "Quiet lead"), ("warning", "Warning"), ("out", "Breaks out"), ("strike", "Strikes"), ("hurt", "Is hurt"), ("death", "Dies")]
    names = dict(windup="WindUp", lead="WindUp", warning="Warning", out="BreakOut", strike="Strike", hurt="Hurt", death="Death")
    lvl = dict(windup=-2, lead=-6, warning=-1, out=2, strike=2, hurt=-2, death=0)
    row(key, 2, "Spines", title, about, [(i, l, d[i][0], False, d[i][1], "S_PD_%s_%s" % (key.split("_")[1], names[i]), "", lvl[i]) for i, l in order if i in d],
        chain=[i for i in ("lead", "warning", "out", "windup", "strike") if i in d])


spine("spine_Lancet", "Lancet spine", "Smallest and quickest: a bundle of thin blades against infantry. The only spine without a death sound.", dict(
    warning=(0.8, "ENDS on the break-out at 0.80 s; quick, high, speeds up"), out=(0.85, "hit at 0.00 s"), strike=(0.7, "stab into flesh at 0.00 s")))
spine("spine_Tusk", "Tusk spine", "One huge tusk that comes up under tanks.", dict(
    lead=(1.0, "leads into the warning, very quiet"), warning=(2.5, "three knocks from below at 0.00, 0.98 and 1.78 s, each harder; ENDS on the break-out at 2.50 s"),
    out=(2.0, "hit at 0.00 s, heaviest of all"), strike=(1.6, "into armour at 0.00 s"), hurt=(0.6, "hit at 0.00 s"), death=(2.6, "falls")))
spine("spine_Scythe", "Scythe spine", "A long blade that swings through a group of soldiers.", dict(
    warning=(1.5, "climbs, ENDS on the break-out at 1.50 s"), out=(2.2, "hit at 0.00 s"), windup=(1.2, "climbs, goes SILENT for the last 0.35 s; the blow comes at 1.20 s"),
    strike=(1.3, "swing at 0.00 s, lands by 0.15 s"), hurt=(0.8, "hit at 0.00 s"), death=(3.2, "falls")))
spine("spine_Quill", "Quill spine", "Throws quills over a long range, as a porcupine that shoots.", dict(
    warning=(1.5, "ENDS on the break-out at 1.50 s"), out=(1.9, "hit at 0.00 s"), windup=(1.2, "swells, ENDS on the throw at 1.20 s"),
    strike=(1.2, "a volley of throws starting at 0.00 s"), hurt=(0.7, "hit at 0.00 s"), death=(2.7, "falls")))
row("living_heart", 2, "Buildings", "Living Heart (headquarters)", "The main building. It beats 45 times a minute, 90 when attacked, so the three beat sounds must work close together.", [
    ("fore", "Small chambers (lub)", 0.9, False, "onset within 0.02 s", "S_PD_Heart_Fore", "", -4),
    ("main", "Large chambers (DUB)", 1.7, False, "onset within 0.02 s, 0.25 s after 'fore' at 45 beats a minute", "S_PD_Heart_Main", "", 0),
    ("open", "Chambers refill", 1.1, False, "soft, onset within 0.03 s", "S_PD_Heart_Open", "", -8),
    ("last", "Last squeeze", 3.4, False, "clenches at 0.00 s and never lets go", "S_PD_Heart_LastSqueeze", "", 1),
    ("sink", "Sinks and dries", 4.6, False, "breath and fluid leave it", "S_PD_Heart_Sink", "", -1)], chain=["#beat", "last", "sink"])
row("chimney", 2, "Buildings", "Cloud Chimney", "Seven tall net columns that sway and blow out swarms and fog.", [
    ("breath", "A small breath", 2.4, False, "soft, comes often", "S_PD_Chimney_Breath", "", -9),
    ("release", "Big release", 6.0, False, "wrings itself for 2.2 s, then seven large clouds from 2.20 s, 0.06 s apart", "S_PD_Chimney_Release", "", 2),
    ("fall", "Falls asleep or dies", 4.8, False, "goes limp, columns hang still from 2.5 s", "S_PD_Chimney_Fall", "", 0),
    ("wake", "Wakes", 3.2, False, "", "S_PD_Chimney_Wake", "", -2)])
row("alerts", 2, "Silent today", "Faction alerts", "The faction has no announcer voice, so events need a sound the player learns. Heard flat, not in the world.", [
    ("attack", "Base is under attack", 1.6, False, "urgent, recognisable within 0.3 s", None, "", 2),
    ("starving", "A building starves", 2.2, False, "it lost its living ground", None, "", 0),
    ("ready", "Creature ready", 1.2, False, "short and pleased", None, "", -2)], new=True)

# ---------------------------------------------------------------- agent 3: Nest, Well, egg, unit attacks, deaths, merging
row("nest_building", 3, "Buildings", "Nest (player building)", "The player's egg-laying nest with cups.", [
    ("hatch", "Cup presses the egg out", 3.2, False, "three presses, the tear at 1.60 s", "S_PD_Nest_Hatch", "", 0),
    ("ripe", "An egg is ready", 1.4, False, "small and inviting, comes often", "S_PD_Nest_Ripe", "", -7),
    ("cut", "Loses its ground", 4.6, False, "sags in 4 s", "S_PD_Nest_Cut", "", -1),
    ("wake", "Wakes again", 3.0, False, "", "S_PD_Nest_Wake", "", -2)])
row("worm_well", 3, "Buildings", "Worm Well", "Three leaning flask necks that swallow; worms come from it.", [
    ("swallow", "One neck swallows", 9.5, False, "narrows, a bulge goes down from about 2 s, lands low at 5 s and runs out along the roots", "S_PD_Well_Swallow", "", -4),
    ("fall", "Falls asleep or dies", 5.0, False, "three mouths shut at about 2.6, 3.0 and 3.4 s", "S_PD_Well_Fall", "", 0),
    ("wake", "Wakes", 3.4, False, "", "S_PD_Well_Wake", "", -2)])
row("egg", 3, "Silent today", "Egg", "The egg lies in a cup of the Heart or a Nest. Something stirs inside it.", [
    ("stir", "Something stirs, looping", 4.0, True, "two bulges travel under the skin", None, "", -6),
    ("hatch", "Hatches", 2.85, False, "three jabs from inside at 0.15, 0.65 and 1.15 s, skin tears into four rags at 1.60 s", None, "", 2),
    ("dies", "Dies in the cup", 1.05, False, "sags", None, "", -2)], new=True, chain=["stir", "hatch"])
row("stings", 3, "Unit attacks", "Small stings", "Crawler, Latcher and Lasher share one spine sound today. Crawlers attack in packs, about once a second each, so keep it short.", [
    ("crawler", "Crawler stabs", 0.5, False, "hit at 0.00 s, comes very often", "S_PD_Lancet_Strike", "Lancet spine strike", -3),
    ("latcher", "Latcher injects a tank", 0.7, False, "through steel at 0.00 s, then it pumps", "S_PD_Lancet_Strike_T2", "Lancet spine strike", 0),
    ("lasher", "Lasher bites and squeezes", 0.8, False, "bite at 0.00 s", "S_PD_Lancet_Strike_T3", "Lancet spine strike", 0)], chain=["#pack", "latcher", "lasher"])
row("worm_bites", 3, "Unit attacks", "Worm bites", "Large round mouths with hooks.", [
    ("burrower", "Burrower bites", 1.2, False, "hit at 0.00 s", "S_PD_Scythe_Strike", "Scythe spine strike", 0),
    ("reclaimer", "Reclaimer bites", 1.4, False, "hit at 0.00 s, crushes steel", "S_PD_Tusk_Strike", "Tusk spine strike", 1),
    ("rootrunner", "Root Runner bores in", 1.4, False, "hit at 0.00 s, a spinning mouth", "S_PD_Tusk_Strike_T2", "Tusk spine strike", 0)])
row("heavy_attacks", 3, "Unit attacks", "Ram drill and quill shot", "The Ram drills every 0.6 s; the Quill Walker shoots a great quill at tanks about every 10 s.", [
    ("ram", "Ram drills", 0.8, False, "hit at 0.00 s; three in a row, 0.6 s apart, must sound like one drill", "S_PD_Tusk_Strike", "Tusk spine strike", 0),
    ("quill", "Quill Walker shoots", 1.6, False, "shot at 0.00 s, must rival a tank gun without being a gun", "S_PD_Quill_Strike", "Quill spine strike", 3)], chain=["#drill", "quill"])
row("mortar", 3, "Unit attacks", "Mortar Bloom", "Lobs spore pods that burst and seed growth.", [
    ("throw", "Throws a pod", 1.3, False, "throw at 0.00 s", "S_PD_Scythe_Strike_T2", "Scythe spine strike", 1),
    ("descent", "Pod comes down", 1.2, False, "warns the victim, ENDS on the burst at 1.20 s", "S_PD_Scythe_WindUp", "Scythe spine wind-up", -2),
    ("burst", "Pod bursts", 2.0, False, "hit at 0.00 s, wet and seeding. Today a normal high-explosive shell plays", None, "", 3)], chain=["throw", "descent", "burst"])
row("bursts", 3, "Unit attacks", "Burster and Husk heads", "The Burster swells for one second and pops. A Husk soldier's head bursts when he turns.", [
    ("swell", "Burster swells", 1.0, False, "ENDS on the pop at 1.00 s, faster and faster. Today's sound lasts 2.5 s, so it is still knocking after the pop", "S_PD_Tusk_Warning", "Tusk spine warning", -1),
    ("pop", "Burster pops", 2.6, False, "hit at 0.00 s", "S_PurpleDeath_NestBurst", "Nest burst; today also with a land mine explosion", 3),
    ("head", "Husk head bursts", 1.2, False, "hit at 0.00 s, small and nasty", "S_PurpleDeath_NestBurst", "Nest burst", 0)], chain=["swell", "pop"])
row("deaths", 3, "Units", "Unit deaths", "Every creature borrows a spine or nest sound when it dies.", [
    ("small", "Latcher and small ones", 0.9, False, "", "S_PD_Lancet_BreakOut", "Lancet spine break-out", -3),
    ("ram", "Ram and Reclaimer (armoured)", 2.6, False, "black glass plates give way", "S_PD_Tusk_Death", "Tusk spine death", 1),
    ("walker", "Quill Walker, Mortar Bloom (long legs)", 2.8, False, "legs fold, falls at about 1 s", "S_PD_Quill_Death", "Quill spine death", 1),
    ("worm", "Burrower, Lasher, Root Runner", 2.8, False, "", "S_PD_Scythe_Death", "Scythe spine death", 0),
    ("swarm", "Swarms scatter", 1.6, False, "a cloud that comes apart", "S_PD_Lancet_BreakOut_T2", "Lancet spine break-out", -2),
    ("fog", "Spore Fog collapses", 3.0, False, "", "S_PurpleDeath_NestBurst", "Nest burst", -1)])
row("merging", 3, "Units", "Merging units", "Small creatures are fed into a bigger one, which gains their gifts. Twelve payments, so the puncture repeats.", [
    ("puncture", "One creature is fed in", 0.6, False, "hit at 0.00 s; comes up to 4 times a second", "S_PD_Lancet_Strike", "Lancet spine strike", -4),
    ("half", "Halfway", 1.4, False, "tension grows", "S_PD_NestClench", "Nest cramp", -1),
    ("complete", "Merge complete", 2.0, False, "the reward: low double knock at 0.00 and 0.28 s, then the new gift", "S_PD_NestClenchDeep", "Deep nest cramp", 2),
    ("abort", "Cancelled", 1.2, False, "an exhale", "S_PD_VehicleFreed", "Vehicle tears loose", -3),
    ("fan", "Ram casts the fan of spines", 1.0, False, "a row of ticks running sideways", "S_PD_Lancet_Warning", "Lancet spine warning", 0),
    ("wire", "Walker's wire springs", 1.4, False, "a taut pluck, snap at 0.00 s", "S_PD_CordSnap", "Cord snap", 1)], chain=["puncture", "puncture", "puncture", "half", "puncture", "puncture", "puncture", "complete"])

# ---------------------------------------------------------------- agent 4: everything that is silent today
row("move_legs", 4, "Silent today", "Movement: legs", "No creature makes a sound when it moves. The engine slot is there and empty; it can follow the speed.", [
    ("crawler", "Crawler pack, looping", 6.0, True, "six small stilt walkers skitter", None, "", -3),
    ("ram", "Ram walks, looping", 6.0, True, "low, plated, heavy as a tank", None, "", 2),
    ("walker", "Quill Walker and Bloom step, looping", 6.0, True, "long legs, a step every 0.75 s", None, "", 1),
    ("burster", "Burster runs, looping", 4.8, True, "a swollen bag that runs, full of fluid", None, "", -1)], new=True)
row("move_worms", 4, "Silent today", "Movement: worms", "Burrower, Lasher, Reclaimer and Root Runner.", [
    ("slither", "Over the ground, looping", 6.0, True, "", None, "", 0),
    ("under", "Under the ground, looping", 6.0, True, "Burrower: earth boils above it. A tell for the enemy", None, "", 0),
    ("dive", "Dives in", 1.6, False, "", None, "", 0),
    ("emerge", "Breaks out", 1.6, False, "hit at 0.00 s", None, "", 3)], new=True, chain=["dive", "under", "emerge"])
row("move_clouds", 4, "Silent today", "Movement: clouds", "Swarms and fog drift over walls. The cloud is your favourite unit, so this row matters most.", [
    ("purple", "Purple Swarm, looping", 8.0, True, "a cloud of virus bodies that eats soldiers", None, "", 0),
    ("rust", "Rust Swarm, looping", 8.0, True, "magnetic bacteria that eat metal", None, "", 0),
    ("feeding", "Swarm feeds, looping", 4.0, True, "the same swarm when it is on a victim", None, "", 3),
    ("fog", "Spore Fog, looping", 10.0, True, "slow glass-spiked fog bank that hides units", None, "", -3)], new=True)
row("move_flyer", 4, "Silent today", "Carrier, Husk Tank and Husk Squad", "A flying crane, a dead T-34 that drives again, and dead riflemen.", [
    ("carrier", "Carrier flies, looping", 6.0, True, "", None, "", 0),
    ("husktank", "Husk Tank drives, looping", 6.0, True, "an engine that is no longer an engine", None, "", 1),
    ("husksquad", "Husk Squad shuffles, looping", 6.0, True, "", None, "", -3)], new=True)
row("replies", 4, "Silent today", "Replies when you select or order them", "Other factions answer with voices; these creatures say nothing. A short creature sound instead of words.", [
    ("small_sel", "Small one selected", 0.6, False, "curious", None, "", -2),
    ("small_go", "Small one ordered", 0.7, False, "eager", None, "", 0),
    ("big_sel", "Big one selected", 0.9, False, "", None, "", 0),
    ("big_go", "Big one attacks", 1.1, False, "a threat", None, "", 2),
    ("cloud_sel", "Cloud selected", 0.8, False, "", None, "", -2)], new=True)
row("hurt", 4, "Silent today", "Units get hurt", "Hits on a creature sound like hits on earth today.", [
    ("small", "Small one hurt", 0.4, False, "hit at 0.00 s", None, "", -2),
    ("plate", "Shot glances off black glass", 0.7, False, "hit at 0.00 s: 'your gun is too small'", None, "", 1),
    ("big", "Big one wounded", 1.0, False, "hit at 0.00 s", None, "", 1),
    ("burning", "Swarm burns, looping", 4.0, True, "flame is what kills swarms; the player should hear that it works", None, "", 0)], new=True)
row("ab_attack", 4, "Silent today", "Abilities: attack", "Built and silent: Ambush, Cilia Surge, Tail Contraction, Charge.", [
    ("ambush", "Crawlers spring an ambush", 0.7, False, "one wet tearing snap at 0.00 s", None, "", 1),
    ("cilia", "Burster cilia surge", 3.0, False, "a wet rushing flutter, starts at once", None, "", -1),
    ("punch", "Latcher tail punch", 1.0, False, "heavy wet metal punch at 0.00 s", None, "", 2),
    ("windup", "Ram winds up", 0.8, False, "ENDS on the rush at 0.80 s", None, "", 0),
    ("rush", "Ram rushes, looping", 3.0, True, "16 m a second straight on", None, "", 1),
    ("impact", "Ram hits and rolls a tank", 2.0, False, "hit at 0.00 s, the tank lands at about 1.2 s", None, "", 4)], new=True, chain=["windup", "rush", "impact"])
row("ab_ground", 4, "Silent today", "Abilities: ground", "Built and silent: Undermine, Root In, Hatch Pod, Lay Artery, Haul.", [
    ("undermine", "Burrower undermines", 1.8, False, "deep grinding that ENDS on the eruption at 1.80 s", None, "", 0),
    ("erupt", "Eruption", 2.0, False, "hit at 0.00 s", None, "", 4),
    ("root", "Husk Tank roots in", 1.6, False, "wet creak and crunch going in", None, "", 0),
    ("unroot", "Husk Tank tears loose", 1.4, False, "", None, "", 0),
    ("hatchpod", "Hatch pod opens", 1.5, False, "wet burst at 0.00 s on landing", None, "", 1),
    ("artery", "Lays an artery, looping", 6.0, True, "", None, "", -4),
    ("haul", "Lasher hauls a tank, looping", 6.0, True, "metal scrapes, wet strain", None, "", 0)], new=True, chain=["undermine", "erupt"])
row("ab_cloud", 4, "Silent today", "Abilities: clouds and air", "Built and silent: Replicate, Disintegrate, Settle, Hot Drop.", [
    ("replicate", "Swarm splits in two", 1.3, False, "wet split", None, "", 0),
    ("disintegrate", "Rust Swarm eats a wreck", 2.4, False, "tearing, grinding metal", None, "", 1),
    ("settle", "Fog settles", 3.0, False, "wet release, then a soft glassy tinkle", None, "", -1),
    ("drop", "Carrier lets go", 0.9, False, "wet snap at 0.00 s", None, "", 0),
    ("land", "Crawler lands", 0.6, False, "hit at 0.00 s", None, "", 0)], new=True, chain=["drop", "land"])

SECTIONS = S
FAMILIES = {
    "A": ("Flesh", "Muscle, sinew, fluid. The path of today's sounds, done with real recordings."),
    "B": ("Glass", "The black volcanic glass and the glass heads with red inside: it rings, sings and shatters."),
    "C": ("Swarm", "Many small hard bodies: clicks, scraping legs, rattles, insect logic."),
    "D": ("Leviathan", "One huge animal far below: whale-like calls, pressure, breath and space."),
    "E": ("Stolen", "What it has eaten: engines, steel, radios, bells and human throats, played by something that does not understand them."),
}
if __name__ == "__main__":
    n = 0
    for a in (1, 2, 3, 4):
        r = [s for s in S.values() if s["agent"] == a]
        c = sum(len(s["slots"]) * (4 if s["new"] else 5) for s in r); sec = sum(sum(x["seconds"] for x in s["slots"]) * (4 if s["new"] else 5) for s in r)
        n += c; print("agent", a, "rows", len(r), "clips", c, "seconds", round(sec))
    print("rows", len(S), "today", sum(not s["new"] for s in S.values()), "clips", n)
