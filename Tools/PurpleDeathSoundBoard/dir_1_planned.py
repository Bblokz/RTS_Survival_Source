from dir_1_base import *
S, Z = 8., 6.
def bed(b, x, db, g=1.): put(b, x * g, 0, db, True)
def rec(rng, name, s, semi, lo, hi, start=2.): return bp(loop(tape(k.raw(name), s + 1.5, (0, semi), (s + 1.5, semi), start=start), s), lo, hi)
# ================ A: flesh
def a_stomach(rng):     # six lumps go down one after the other, each lower; the wall kneads twice, slowly
    b = buf(S)
    for i in range(6): t = i * S / 6; put(b, glug(rng, 190 - 18 * i, .24 + .02 * i), t, -5 - .6 * i, True); put(b, bell_curve(slurp(rng, .8, -6 - 1.5 * i, -12 - 1.5 * i), .4, .8), t + .12, -8, True)
    bed(b, rec(rng, "S_ParisLiving_Sludge", S, -4, 60, 1200), -4, swell(S, 4, (0, .4), (1.8, 1), (4, .4))); x = np.concatenate([k.pick(rng, "foley_sports_bag_movements_*") for _ in range(5)]); bed(b, bp(grains(x, rng, S, .4, 8, 1, (-17, -12), True), 70, 900), -7, swell(S, 4, (0, .2), (1.8, 1), (3, .3), (4, .2))); return b
def a_womb(rng):        # two hearts, a slow large one and a quick small one behind a wall of water; something turns over
    b = buf(S)
    for i in range(8): put(b, bp(meat(rng, -13, .35), 60, 700), i, -2, True); put(b, bp(meat(rng, -10, .3), 60, 700), i + .27, -7, True)
    for i in range(18): put(b, bp(R(rng, "bullet_impact_body_thump_*", 1, .12), 250, 1500), i * S / 18, -12 - 3 * (i % 2), True)
    bed(b, rec(rng, "S_BerlinSpot_HarbourLap", S, -3, 80, 900), -7)
    for t in (2.2, 6.1): put(b, bell_curve(bp(bag(rng, 1.3, -10, -6), 100, 1200), .5), t, -8, True); put(b, bell_curve(slurp(rng, .9, -14, -9), .5), t + .3, -10, True)
    return b
def a_kiln(rng):        # a pot of tar: thick bubbles that swell and flop, crust that tears
    b = buf(S)
    for t in times(rng, S, 4.5): put(b, glug(rng, rng.uniform(65, 170), rng.uniform(.16, .4)), t, -2 - rng.uniform(0, 9), True); 
    for t in np.arange(0, S, 1.) + rng.uniform(-.3, .3, 8): put(b, bp(meat(rng, -9, .25), 80, 1500), t, -9 - rng.uniform(0, 5), True)
    bed(b, rec(rng, "S_BerlinSpot_BusFire", S, -17, 60, 700), -6); put(b, scatter(rng, S, times(rng, S, 5), lambda r: bp(R(r, "S_Cactus_Destroyed*", -3, .08), 300, 2500), -12, 0, True), 0, -13, True); return b
def a_knot(rng):        # taut skin over nerves: small twitches run from one side to the other
    b = buf(S)
    for t0, n, up in ((.0, 9, 1), (1.7, 6, -1), (3.1, 11, 1), (5.2, 7, -1), (6.5, 8, 1)):
        for i in range(n): put(b, bp(R(rng, "foley_object_grab_pickup_rough_*", -8 + up * i, .09), 150, 1800), t0 + .075 * i, -4 - abs(i - n / 2), True)
    x = np.concatenate([k.pick(rng, "bow_crossbow_arrow_draw_stretch2_*") for _ in range(7)]); bed(b, bp(grains(x, rng, S, .3, 9, 1, (-15, -9), True), 100, 1500), -4); bed(b, rec(rng, "S_ParisLiving_Sludge", S, 2, 100, 1000), -12); return b
def a_grazer(rng):      # it drags itself, bites, and passes the bite back through six chambers
    b = buf(Z)
    for t, d in ((0, 0), (.5, -4), (3., -1), (3.5, -5)): put(b, bp(R(rng, "footstep_ice_crunchy_land_*", -9, .4), 80, 1600), t, d, True)
    for i in range(6): put(b, glug(rng, 180 - 15 * i, .2), 1. + .3 * i + 1.4 * (i > 2), -4 - .5 * i, True)
    for t in (.3, 3.3): put(b, bell_curve(bag(rng, 2.2, -13, -9), .5), t, -4, True); put(b, bell_curve(slurp(rng, 1.6, -12, -7), .6), t + .4, -7, True)
    bed(b, rec(rng, "S_ParisLiving_Sludge", Z, -3, 70, 900), -9); return b
# ================ B: glass
def bottle(rng, f, s=.35):
    """A drop of thick fluid that rises in a glass flask."""
    n = int(s * SR); q = np.arange(n) / n; return pd.unit(sum(.5 ** i * osc(f * p * (1 + .5 * q ** 2)) for i, p in enumerate((1, 1.58, 2.32))) * np.sin(np.pi * q ** .5) ** 1.5 + .25 * glass(rng, 3 * f, s, .05, False))
def b_stomach(rng):     # six flasks filled in turn; fluid bubbles through glass necks
    b = buf(S); F = (247, 220, 294, 196, 262, 175)
    for i, f in enumerate(F):
        t = i * S / 6 + .03; put(b, glass(rng, 2 * f, .9, .2, False), t, -9, True)
        for j in range(4): put(b, bottle(rng, f * (1 + .07 * j), .3 - .03 * j), t + .1 + .19 * j, -3 - 2 * j, True)
    for f, d in ((175, -10), (262, -15)): bed(b, loop(bowed(f, S + 1.5, rng, (1, 1.58, 2.32), .2), S), d)
    bed(b, rec(rng, "S_ParisLiving_Sludge", S, 6, 200, 2000), -12); return b
def b_womb(rng):        # rows of jars that hum; what is inside taps softly on the glass
    b = buf(S)
    for f, a, d in ((147, 0, 0), (155, 3, -3), (220, 5, -4), (311, 2, -9)): bed(b, loop(bowed(f, S + 1.5, rng, (1, 1.58, 2.32, 3.41), .35), S), d, swell(S, S, (0, .55), (1 + a, 1 if a else .8), (7, .5), (S, .55)))
    for t0, f, n in ((.6, 392, 2), (2.1, 523, 3), (3.9, 330, 2), (5.3, 440, 4), (6.9, 587, 2)):
        for j in range(n): put(b, glass(rng, f, .4, .05), t0 + .17 * j + rng.uniform(0, .03), -8 - 2 * j, True)
    return b
def b_kiln(rng):        # a roar behind the door, glass is drawn out and sings, cooled pieces tick
    b = buf(S); bed(b, loop(hiss(rng, S + 1.5, ((0, 260), (4, 420), (S + 1.5, 260)), .5), S), -7); bed(b, rumble(rng, S, 60, 300), -11)
    for t, f, z in ((.2, 330, 523), (2.9, 294, 440), (5.5, 370, 587)): put(b, bell_curve(bowed(glis(f, z, 2.4), 2.4, rng, THICK[:4], .5), .6), t, 0, True)
    put(b, scatter(rng, S, times(rng, S, 5), lambda r: glass(r, r.uniform(700, 2600), .4, .05), -14, 0, True), 0, -7, True); return b
def b_knot(rng):        # thin rims that turn towards you: three notes drift against each other and never settle
    b = buf(S)
    for f, c, p, d in ((392, 1, 0, -1), (415, 2, 2, -4), (587, 1, 5, -7), (196, 1, 3, -3)): x = loop(bowed(f * 2 ** (.35 * np.sin(TAU * (c * tt(S + 1.5) / S) + p) / 12), S + 1.5, rng, (1, 1.58, 2.32), .15), S); bed(b, x, d, .55 + .45 * np.sin(TAU * c * tt(S) / S + p))
    put(b, scatter(rng, S, times(rng, S, 3), lambda r: glass(r, r.uniform(1200, 3000), .25, .03), -12, 0, True), 0, -16, True); return b
def b_grazer(rng):      # crystals crushed between glass teeth, twice in six seconds, splinters slide down inside
    b = buf(Z)
    for t, d in ((0, 0), (1., -5), (3., -1), (4., -6)): put(b, ice(rng, -2, .5), t, d, True); put(b, smash(rng, .9, 24, 900, 3800, -2, 131), t + .03, d - 3, True); put(b, shards(rng, 1.4, 26, 1200, 4200, 1.2, .03), t + .25, d - 8, True)
    for t, f in ((.3, 208), (3.3, 185)): put(b, bell_curve(bowed(glis(f, f * 1.2, 2.4), 2.4, rng, THICK[:4], .8), .5), t, -6, True)
    bed(b, loop(bowed(139, Z + 1.5, rng, THICK[:4], .4), Z), -12); return b
# ================ D: leviathan
def d_stomach(rng):     # the belly of something asleep: two long rumbles roll through, air shifts
    b = buf(S)
    for t, a, m, z, d in ((.2, 62, 104, 52, 0), (4.3, 55, 82, 65, -2)): x = moan(rng, 3.2, ((0, a), (1.2, m), (2., a * 1.1), (3.2, z)), .8, 1., 14) * (.35 + .65 * np.abs(smooth(rng, len(tt(3.2)), 4, 11))); put(b, bell_curve(x, .45), t, d, True)
    bed(b, rumble(rng, S, 50, 320), -9); put(b, bell_curve(lung(rng, 2.6, ((0, 300), (2.6, 600))), .6), 2.4, -10, True); return space(b, rng, .6, .25, 60, 1000, True)
def d_womb(rng):        # it hums to its young: a low phrase, and small muffled voices that copy it
    b = buf(S); w = lambda s, *p: bell_curve(moan(rng, s, p, .6, .15), .4, 1.2)
    put(b, w(2.6, (0, 98), (.9, 131), (2.6, 110)), .1, 0, True); put(b, w(2.4, (0, 110), (.8, 117), (2.4, 87)), 2.6, -2, True)
    for t, f, d in ((5.1, 294, -13), (5.6, 311, -15), (6.3, 277, -14), (6.9, 330, -17)): put(b, bp(w(.8, (0, f), (.25, f * 1.3), (.8, f * .9)), 60, 700), t, d, True)
    bed(b, loop(moan(rng, S + 1.5, ((0, 65), (S + 1.5, 65)), .7, .4, 10), S), -5); bed(b, loop(lung(rng, S + 1.5, ((0, 220), (4, 340), (S + 1.5, 220))), S), -17); return space(b, rng, 1.2, .45, 60, 1500, True)
def d_kiln(rng):        # lungs as bellows: air in, fire answers, air in, fire answers
    b = buf(S)
    for i in range(2):
        put(b, sh(lung(rng, 1.7, ((0, 350), (1.7, 1100))), (0, 0), (1.4, 1), (1.7, 0)), 4 * i, -5, True); put(b, sh(lung(rng, 2.8, ((0, 800), (.4, 520), (2.8, 180)), (110, 240, 520)), (0, 0), (.25, 1), (2.8, 0)), 4 * i + 1.65, 0, True); put(b, sh(moan(rng, 2.4, ((0, 73), (2.4, 49)), .85, 1.6, 14), (0, 0), (.25, 1), (2.4, 0)), 4 * i + 1.7, -4, True)
    bed(b, rumble(rng, S, 45, 200), -10); return space(b, rng, .8, .25, 60, 1500, True)
def d_knot(rng):        # it holds its breath and listens: very soft sweeps turn round like a head
    b = buf(S); bed(b, loop(hiss(rng, S + 1.5, ((0, 320), (2, 900), (4, 400), (6, 1150), (S, 320), (S + 1.5, 800)), .3), S), 0, swell(S, 4, (0, .35), (2, 1), (4, .35))); bed(b, loop(moan(rng, S + 1.5, ((0, 123), (3, 126), (6, 121), (S + 1.5, 123)), .45, .05, 6), S), -5, swell(S, S, (0, .5), (3, 1), (5, .4), (S, .5)))
    for t, d in ((1.2, -9), (5.3, -11)): put(b, bell_curve(moan(rng, 1.4, ((0, 247), (.7, 262), (1.4, 247)), .4, .03), .4), t, d, True)
    return space(b, rng, 1.6, .6, 80, 2000, True)
def d_grazer(rng):      # a whale on land: heaves itself on, sighs, purrs while it chews
    b = buf(Z); put(b, sh(lung(rng, 2.2, ((0, 600), (2.2, 200)), (150, 330, 700)), (0, 0), (.3, 1), (2.2, 0)), 0, -4, True); put(b, bell_curve(moan(rng, 2., ((0, 73), (.7, 110), (2., 65)), .78, .6, 12), .4), .1, -1, True)
    bed(b, bp(grains(np.concatenate([k.pick(rng, "S_SmallStoneObj_Collapse_*") for _ in range(3)]), rng, Z, .4, 8, 1, (-17, -11), True), 60, 900), -3, swell(Z, 3, (0, .2), (1.6, 1), (3, .2))); bed(b, loop(moan(rng, Z + 1.5, ((0, 46), (Z + 1.5, 46)), .88, 1.8, 16), Z), -5, swell(Z, Z, (0, .2), (2, .4), (4, 1), (Z, .2))); return space(b, rng, .6, .2, 60, 1200, True)
# ================ E: stolen
def relay(rng): return lay(.1, (bp(R(rng, "metal_tin_impacts_soft_*", 9, .05), 500, 4500), 0, 0), (ping(rng, rng.uniform(900, 1500), .1, .012), 0, -4))
def e_stomach(rng):     # a factory hall: pump, six buckets on a chain, a valve
    b = buf(S)
    for i in range(6): t = i * S / 6; put(b, bp(R(rng, "metal_drum_impact_thud_*", -3 - i % 2 * 2, .4), 150, 1800), t, -5, True); put(b, bp(R(rng, "chair_frame_metal_creak_squeak_*", -6, .5), 250, 2600), t + .5, -10, True); put(b, bp(R(rng, "metal_tin_impacts_soft_*", -4, .2), 250, 3000), t + .16, -11, True)
    bed(b, rec(rng, "S_ParisLiving_Pump", S, 3, 80, 2000), -2); bed(b, rec(rng, "background_hum_engine_motor_ambience_02", S, -4, 150, 1500, 0), -7)
    put(b, bell_curve(bp(hiss(rng, 1.4, ((0, 1800), (1.4, 900)), .4), 300, 3500), .2), 3.9, -11, True); return b
def e_womb(rng):        # a field hospital: someone breathes in a mask, murmurs on a radio, a bone saw in the next room
    b = buf(S); m = k.raw("SW_GasMask")
    for i in range(2): put(b, bell_curve(bp(tape(m, 1.8, (0, -5), (1.8, -4), start=1.5 + 7 * i), 250, 2600), .5), 4 * i + .1, -1, True); put(b, bell_curve(bp(tape(m, 2., (0, -7), (2., -10), start=4.2 + 7 * i), 200, 2200), .3), 4 * i + 2., 0, True)
    for t, n, z in ((.9, 110, 98), (3.2, 131, 104), (5.6, 98, 104)): put(b, bell_curve(bp(men(rng, 1.7, (n,), ((500, 900, 2300), (350, 1700, 2400), (600, 1000, 2400), (400, 750, 2200)), 12 * np.log2(z / n), .4), 150, 1400), .4), t, -6, True)
    bed(b, radio(rec(rng, "S_BerlinSpot_TowerChatter", S, -6, 300, 1800, 4), 400, 1300, 2), -11); put(b, bell_curve(bp(tape(k.raw("knife_cutting_metal_03"), 1.9, (0, -14), (1.9, -13)), 250, 2200), .5), 6., -13, True); bed(b, rec(rng, "engine_generator_loop_02", S, -5, 100, 800, 0), -12); return b
def e_kiln(rng):        # a glassworks that runs without workers: blower, motor, tongs on a rail
    b = buf(S); bed(b, rec(rng, "S_ParisLiving_VentFan", S, 7, 120, 1500), -5); bed(b, rec(rng, "engine_generator_loop_01", S, 5, 150, 1500, 0), -6)
    for i, t in enumerate((0, .45, 2., 3.1, 4., 4.45, 6., 7.1)): put(b, church(rng, (370, 440, 294, 349)[i % 4], .8, .16), t, -3 - 2 * (i % 2), True); put(b, bp(R(rng, "metal_tin_impacts_soft_*", -2, .15), 300, 3500), t, -10, True)
    return b
def e_knot(rng):        # a telephone exchange that listens in: relays run, lines whisper, a tone that is almost a voice
    b = buf(S)
    for t0, n, g in ((.1, 7, .07), (1.5, 4, .11), (2.6, 10, .055), (4.3, 5, .09), (5.4, 3, .16), (6.4, 9, .06)): put(b, clicks(rng, np.arange(n) * g, n * g + .2, relay, .2), t0, -4 - rng.uniform(0, 4), True)
    c = rec(rng, "S_BerlinSpot_TowerChatter", S, -3, 300, 2500, 9); bed(b, radio(c, 450, 1700, 2), -3, .5 + .5 * smooth(rng, len(b), .15, .7)); bed(b, radio(rec(rng, "S_BerlinSpot_RadioStatic", S, -4, 300, 2500, 6), 500, 1800, 2), -9)
    put(b, bell_curve(radio(men(rng, 2.4, (147,), ((350, 1000, 2300), (600, 1000, 2400), (300, 800, 2200)), -2, .2), 400, 1800, 1.5), .5), 3.2, -14, True); bed(b, rec(rng, "background_hum_engine_motor_ambience_01", S, 0, 150, 900, 0), -9); return b
def e_grazer(rng):      # a threshing machine that has swallowed scrap; the belt slips once a turn
    b = buf(Z)
    for i in range(12): put(b, bp(R(rng, "S_KU_Crush_ScrapMetal_*", -5, .3), 200, 3000), i * Z / 12, (-1, -7, -4, -8)[i % 4], True)
    for i in range(24): put(b, bp(R(rng, "metal_tin_impacts_soft_*", -6 + i % 2, .1), 250, 3000), i * Z / 24, -10, True)
    for t in (1.1, 4.1): put(b, bell_curve(bp(tape(k.pick(rng, "metal_scrape_deep_grind_squeak_0[2356]"), 1.1, (0, 2), (1.1, -2)), 200, 3000), .5), t, -5, True)
    bed(b, rec(rng, "truck_low_engine_rattle_loop", Z, 9, 150, 2500, 0), -4); bed(b, rec(rng, "engine_generator_loop_03", Z, 7, 200, 2500, 0), 0); return b

_ = lambda *a: dict(zip(("name", "line", "made", "slots"), a))
def five(p): return {n: globals()["%s_%s" % (p, n)] for n in ("stomach", "womb", "kiln", "knot", "grazer")}
D = {"planned": fam({
    "A": _("Organs at work", "Lumps gulp down, two hearts beat behind water, tar bubbles, skin twitches, and the harvester chews and swallows.", "bubbles, sludge, sacks, flesh hits, bow strings, ice crunch", five("a")),
    "B": _("Glassworks alive", "Fluid climbs through flasks, jars hum while something taps inside, drawn glass sings, thin rims waver, crystals are crushed.", "rubbed and struck glass, fire-like air, crushed ice", five("b")),
    "D": _("Parts of one giant", "A belly rumbles, a low voice hums to its young, lungs work as bellows, soft sweeps listen, and a whale on land heaves and purrs.", "gliding animal voice, breath, slowed stone, cave", five("d")),
    "E": _("Factory without people", "A pump and bucket chain, a mask breathing in a field hospital, a blower and tongs on a rail, a telephone exchange that listens, a thresher full of scrap.", "pumps, generators, gas mask, radio, relays, scrap", five("e"))}, A=(50, 1300, 1.2), B=(140, 6000, 1.4), D=(40, 1300, 1.1), E=(180, 4200, 1.3))}
