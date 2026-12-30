from dir_1_base import *
G = 10.
def rock(rng, semi, s=.4): return R(rng, "S_KU_Crush_Rock_*", semi, s, .5)
def dust(rng, s, rate, ring=False, lo=700, hi=3400): return scatter(rng, s, times(rng, s, rate), lambda r: bp(R(r, "footstep_gravel_slide_*", r.uniform(-3, 5), .06), lo, hi), -16, 0, ring, 20)
def crack_at(b, t, *xs):
    for x, db in xs: put(b, cut(x, .5, .0008, .25), t, db)
def hold(x, a, b): return x * np.linspace(0, 1, len(x)) ** 1.6 * (b - a) + a * x
def accel(n, end, p=.55): return end * np.linspace(0, 1, n) ** p
# ---- A: lips and a stomach round a house
def a_wrap(rng):    # two wet slaps on the wall, hide is pulled round it, beams crunch, it swallows
    s = 3.2; return lay(s, (meat(rng, -8, .6), 0, -2), (water(rng, -7, 1.), .02, -5), (meat(rng, -10, .6), .5, -1), (water(rng, -9, 1.), .52, -5), (bell_curve(bag(rng, 1.9, -9, -3), .7), .7, 0), (bell_curve(rope(rng, 1.6, -12, -3), .75), .9, -3), (R(rng, "S_KU_Crush_FenceWood_*", -8, .7), 1.75, -5), (rock(rng, -6), 2.1, -5), (meat(rng, -13, .7), 2.3, 0), (glug(rng, 95, .35), 2.45, -3))
def a_gnaw(rng):    # slow chewing: jaw closes on rubble, wet, eight times in ten seconds, never quite even
    b = buf(G)
    for i in range(8):
        t = 1.25 * i + rng.uniform(-.1, .1); put(b, bell_curve(bp(k.seconds(R(rng, "footstep_gravel_slide_*", -10), .6, rng), 90, 1300), .5), t, -2 + rng.uniform(-3, 0), True); put(b, bell_curve(slurp(rng, .8, -13, -5), .6), t + .4, -4 + rng.uniform(-3, 0), True); put(b, bp(meat(rng, -12, .4), 60, 900), t + .18, -6, True)
    put(b, bp(loop(sludge(rng, G + 1.5, -4), G), 60, 900), 0, -8, True); return b
def a_str(rng):     # muscle hauls in three pulls, each longer; wood gives at 4.0
    b = buf(4.5)
    for t, d, a, z, db in ((0, 1., -12, -7, -7), (1.1, 1.2, -10, -4, -4), (2.4, 1.6, -8, 1, 0)): put(b, hold(rope(rng, d, a, z), .3, 1), t, db); put(b, hold(bag(rng, d, a, z), .3, 1), t, db - 4); put(b, meat(rng, -10, .4), t, db - 4)
    for t in accel(9, 3.9): put(b, R(rng, "S_KU_Crush_FenceWood_*", -5, .25), t, -16 + 3 * t)
    crack_at(b, 4., (R(rng, "S_Tree_Destruction_2", -4, .5, .5), 3), (R(rng, "S_KU_Crush_Stump_*", -7, .5, .5), 3), (meat(rng, -9, .5), 0)); return b
# ---- B: glass grows over the walls
def b_wrap(rng):    # frost runs up, faster; the glass closes with one note
    s = 3.2; return lay(s, (scatter(rng, s, 2.4 * np.linspace(0, 1, 90) ** .6 + rng.uniform(-.03, .03, 90), crackle_glass, -14, 0, gain=lambda t: -12 + 5 * t), 0, -2), (sh(bowed(glis(220, 440, 2.5), 2.5, rng, THICK[:4], .5), (0, 0), (2.4, 1), (2.5, 0)), 0, -3), (R(rng, "footstep_ice_crack_spilt_01_long", -5, 2., .3), .5, -8), (glass(rng, 330, .8, .4), 2.4, 0), (ice(rng, -4, .3), 2.4, -5))
def b_gnaw(rng):    # a glass blade drawn to and fro over brick
    b = buf(G); g = swell(G, 2.5, (0, .15), (.7, 1), (1.2, .2), (1.9, .8), (2.5, .15))
    x = loop(bowed(np.exp(np.interp(tt(G + 1.5) % 2.5, (0, .7, 1.25, 1.9, 2.5), np.log((262, 330, 277, 311, 262)))), G + 1.5, rng, (1, 1.58, 2.32, 3.41), .9), G) * g; put(b, x, 0, 0, True)
    put(b, bp(loop(k.seconds(np.concatenate([k.pick(rng, "footstep_concrete_slide_*") for _ in range(12)]), G + 1.6, rng), G), 400, 3500) * g, 0, -6, True); put(b, scatter(rng, G, times(rng, G, 6), crackle_glass, -12, 0, True), 0, -11, True); return b
def b_str(rng):     # a pane bends: two notes climb apart, cracks run, it breaks
    b = buf(4.5); g = np.linspace(.15, 1, len(tt(4.)))
    for f, z, d in ((247, 494, 0), (253, 392, -3)): put(b, bowed(glis(f, z, 4.), 4., rng, THICK[:4], .6) * g ** 1.3, 0, d - 2)
    put(b, scatter(rng, 4., accel(34, 3.95, .5), crackle_glass, -8, 0, gain=lambda t: -14 + 3.5 * t), 0, -3); crack_at(b, 4., (smash(rng, .5, 50, 900, 4600, -4, 196), 5), (R(rng, "footstep_ice_crack_spilt_01_short", -6, .5, .5), 1)); return b
# ---- C: termites
def c_wrap(rng):    # they arrive from one side, cover the wall, settle
    s = 3.2; return lay(s, (scatter(rng, s, np.sort(np.concatenate([2.9 * rng.beta(2.6, 1.8, 170), rng.uniform(0, 1.2, 14)])), lambda r: bigleg(r) if r.random() < .3 else leg(r), -14, 0), 0, 0), (sh(wings(rng, 1.7, 14, 120, 260), (0, 0), (.4, 1), (1.7, 0)), .1, -4), (shell(rng, 200, .4), 2.3, -4), (sh(ratchet(rng, .8, ((0, 40), (.8, 9)), bigleg), (0, 1), (.8, .2)), 2.35, -4))
def c_gnaw(rng):    # mandibles: chewing at three spots, each with its own rhythm, dust falls
    b = buf(G)
    for j, (r, f) in enumerate(((3.4, 800), (5.2, 1350), (7.6, 1050))):
        n = int(r * G); t = (np.arange(n) + rng.uniform(-.12, .12, n)) / r; q = rng.permutation([.12, .3, .5, .75, 1, .9]); g = swell(G, G, *[(i * G / 6, q[i % 6]) for i in range(7)])
        put(b, clicks(rng, t, G, lambda r_: decay(lay(.05, (chitin(r_, f, f * 1.2, .01), 0, 0), (bp(R(r_, "bullet_impact_wood_light_*", 2, .05), 400, 3000), 0, -2)), .014), .25, True) * g, 0, -2 - j, True)
    put(b, dust(rng, G, 14, True), 0, -13, True); return b
def c_str(rng):     # they bore faster and faster, all stop, a breath of nothing, it cracks
    b = buf(4.5); put(b, sh(ratchet(rng, 3.6, ((0, 7), (2., 16), (3.6, 58)), lambda r: lay(.12, (bigleg(r), 0, 0), (chitin(r, 800, 1500, .01), 0, -3))), (0, .25), (3.4, 1), (3.6, .9)), 0, -1); put(b, sh(stridulate(rng, 3.6, glis(20, 110, 3.6), (520, 980, 1700), 9), (0, 0), (3.5, 1), (3.6, 0)), 0, -7); put(b, R(rng, "bullet_impact_wood_light_*", -5, .2), 3.82, -14)
    crack_at(b, 4., (R(rng, "S_Tree_Destruction_3", -1, .5, .5), 3), (R(rng, "S_KU_Crush_FenceWood_*", -4, .5, .5), 4), (shell(rng, 240, .5), 3)); return b
# ---- D: the house sinks under water
def d_wrap(rng):    # a shadow comes, pressure closes, the house hums back
    s = 3.2; return space(lay(s, (sh(moan(rng, 2.6, ((0, 55), (1.6, 98), (2.6, 65)), .8, .7, 14), (0, 0), (1.5, 1), (2.6, 0)), 0, 0), (sh(lung(rng, 2., ((0, 250), (2., 700))), (0, 0), (1.7, 1), (2., 0)), .1, -9), (boom(rng, 58, 1.2, .25), 1.9, 0), (bp(rock(rng, -14, .7), 60, 900), 1.92, -6), (moan(rng, 1.1, ((0, 131), (1.1, 117)), .5, .1) * np.exp(-tt(1.1) / .4), 1.95, -6)), rng, .8, .3)
def d_gnaw(rng):    # molars as large as cars: two slow grinds, a low contented hum
    b = buf(G); x = np.concatenate([k.pick(rng, "S_SmallStoneObj_Collapse_*") for _ in range(3)]); gr = bp(grains(x, rng, G, .5, 7, 1, (-19, -13), True), 40, 900); put(b, gr * swell(G, 5., (0, .3), (1.3, 1), (2.4, .35), (3.6, .9), (5., .3)), 0, 0, True)
    put(b, loop(moan(rng, G + 1.5, ((0, 62), (2.5, 69), (5, 62), (7.5, 73), (G + 1.5, 62)), .78, .8, 14), G) * swell(G, 5., (0, .6), (1.3, .4), (2.6, 1), (5., .6)), 0, -4, True); return b
def d_str(rng):     # pressure climbs in one long groan until the wall cannot
    b = buf(4.5); put(b, hold(moan(rng, 4., ((0, 46), (1.5, 65), (2.6, 62), (4., 156)), .8, 1.2, 15), .25, 1), 0, 0); put(b, hold(lung(rng, 4., ((0, 200), (4., 1100))), .1, 1), 0, -8); put(b, hold(rumble(rng, 4., 45, 260), .2, 1), 0, -7)
    for t in (1.3, 2.4, 3.1, 3.55): put(b, boom(rng, 80, .5, .08), t, -10 + 2 * t)
    crack_at(b, 4., (boom(rng, 70, .5, .2), 5), (bp(rock(rng, -10, .5), 60, 1800), 3)); return b
# ---- E: the house's own things are used against it
def e_wrap(rng):    # doors slam one after another, a tram bell is choked, a shutter rattles shut
    s = 3.2; b = lay(s, (hull(rng, 2.4, -2, 4, "door_A_creak_*"), .3, -3))
    for i, t in enumerate((0, .7, 1.25, 1.65, 1.95, 2.2)): put(b, R(rng, "metal_tin_impacts_deep_*", -4 + i, .4), t, -4 + .5 * i); put(b, R(rng, "bullet_impact_wood_heavy_*", -8 + i, .4), t, -2 + .4 * i)
    put(b, church(rng, 587, .7, .35), 1.0, -5); put(b, church(rng, 587, .5, .3), 1.35, -6); put(b, church(rng, 587, .12, .04), 1.6, -4); put(b, bp(steel(rng, 0, .8), 200, 4000), 2.45, 0); return b
def e_gnaw(rng):    # a stone mill that runs on a bad bearing
    b = buf(G); r = G / 9; m = R(rng, "S_SmallStoneObj_Collapse_*", -5, .5, .4)
    put(b, bp(loop(tape(np.concatenate([k.raw("metal_scrape_deep_grind_squeak_05"), k.raw("metal_scrape_deep_grind_squeak_07")]), G + 1.5, (0, 0), (G + 1.5, 0)), G), 200, 3000) * swell(G, r, (0, 1), (.4, .35), (.8, .7), (r, 1)), 0, -3, True); put(b, bp(loop(motor(rng, G + 1.5, (0, 2), name="engine_generator_loop_01"), G), 120, 1500), 0, -5, True)
    for i in range(9): put(b, bp(k.pitched(m, rng.uniform(-1, 1)), 200, 2600), i * r, -4 + rng.uniform(-2, 0), True); put(b, bp(R(rng, "chair_frame_metal_creak_squeak_*", -5, .5), 300, 2800), i * r + .55, -9 + rng.uniform(-3, 0), True)
    return b
def e_str(rng):     # girders shriek higher, rivets jump, a window siren; the beam breaks
    b = buf(4.5); put(b, hold(hull(rng, 4., -5, 7, "door_creak_long_0[13]"), .25, 1), 0, -9); put(b, hold(bp(tape(k.raw("S_BerlinSpot_GirderGroan"), 4., (0, 2), (4., 10), start=2), 150, 3000), .5, 1), 0, 0); put(b, hold(siren(rng, 4., (0, 233), (1.2, 247), (4., 415)), .15, 1), 0, -4)
    for i, t in enumerate(accel(10, 3.85, .6)): put(b, ping(rng, rng.uniform(500, 1500), .5, .1), t, -8 + 2.4 * t); put(b, R(rng, "metal_tin_impacts_soft_*", 0, .2), t, -13 + 2.4 * t)
    crack_at(b, 4., (steel(rng, -5, .5), 4), (R(rng, "bullet_impact_metal_heavy_*", -6, .5, .5), 4), (R(rng, "S_KU_Crush_ScrapMetal_*", -5, .5, .5), 1)); return b

_ = lambda *a: dict(zip(("name", "line", "made", "slots"), a))
D = {"ruin": fam({
    "A": _("Chewed house", "Wet slaps on the wall, hide pulls round it; then slow chewing on rubble, and three hard hauls until the timber breaks.", "flesh hits, sacks, water, gravel, breaking wood", dict(wrapped=a_wrap, gnaw=a_gnaw, strains=a_str)),
    "B": _("Overgrown with glass", "Glass crackles up the wall and closes with a note; a glass blade rubs brick, and a pane bends until it shatters.", "rubbed glass, ice cracks, brick scrapes", dict(wrapped=b_wrap, gnaw=b_gnaw, strains=b_str)),
    "C": _("Termites", "A swarm lands and covers the wall, gnaws at three places at once, bores faster, falls silent, and it cracks.", "wood and leg taps, wings, gravel, a falling tree", dict(wrapped=c_wrap, gnaw=c_gnaw, strains=c_str)),
    "D": _("House under the sea", "Pressure closes round the house, huge slow molars grind it, and one groan climbs until the wall gives.", "gliding animal voice, slowed stone, booms, breath", dict(wrapped=d_wrap, gnaw=d_gnaw, strains=d_str)),
    "E": _("Its own doors", "Doors slam one after another and a tram bell is choked; a stone mill turns on a bad bearing; girders sing higher with a siren in them, and break.", "doors, bells, girders, a siren, a generator, scrap", dict(wrapped=e_wrap, gnaw=e_gnaw, strains=e_str))}, A=(50, 1700, 1.2), D=(40, 1200, 1.1), C=(380, 4200, 1.5))}
