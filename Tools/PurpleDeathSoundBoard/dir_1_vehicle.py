from dir_1_base import *
V = 10.
def plate(rng, semi=-4, s=.8, f=175): return lay(s, (ring_modes(f, s, rng, .22, (1, 1.62, 2.41, 3.3, 4.7), .7, .006), 0, -2), (R(rng, "metal_drum_impact_thud_*", semi, s), 0, 0))
def tank(rng, s, *pts, name="S_Medium_Tank_Driving_Slow"): return bp(motor(rng, s, *pts, name=name), 60, 3000)
# ---- A: a mouth of meat
def a_caught(rng):  # a wet hand slaps on the hull, a second one, then it sucks tight
    return lay(1.8, (meat(rng, -6, .6), 0, 0), (bp(plate(rng, -5, .6), 60, 1200), 0, -4), (water(rng, -5, 1.), .01, -3), (meat(rng, -8, .6), .34, -2), (bell_curve(slurp(rng, 1.2, -14, 0), .75), .5, -2), (bell_curve(rope(rng, 1., -10, -4), .7), .7, -6))
def a_climb(rng):   # suckers: each sets, holds, pops loose a hand higher; the hull thuds dully under them
    b = buf(V)
    for t in np.arange(0, V, .5) + rng.uniform(-.16, .16, 20): put(b, bell_curve(slurp(rng, rng.uniform(.3, .55), -10, 2), .7), t, -3 - rng.uniform(0, 6), True); put(b, glug(rng, rng.uniform(190, 330), .09), t + .45, -8 - rng.uniform(0, 5), True)
    put(b, bp(loop(sludge(rng, V + 1.5, -2), V), 70, 1200), 0, -6, True)
    for t in np.arange(0, V, 1.25) + rng.uniform(0, .4, 8): put(b, bp(plate(rng, -9, .5), 60, 700), t, -9 - rng.uniform(0, 3), True)
    return b
def a_groan(rng):   # muscle squeezes: three contractions, the plates bulge
    b = buf(3.4)
    for t, d in ((0, -3), (.95, -1), (1.95, 0)): put(b, meat(rng, -12, .7), t, d - 2); put(b, bell_curve(rope(rng, 1.1, -14, -5 + t), .6), t, d - 1); put(b, bell_curve(bp(hull(rng, 1., -9, -6), 60, 1000), .5), t + .1, d - 3); put(b, bp(R(rng, "metal_tin_impacts_wobble_bend_*", -10, .6), 60, 1500), t + .35, d - 2)
    put(b, slurp(rng, 1., -8, -14), 2.4, -8); return b
def a_taken(rng):   # it folds over in three wet waves, air bubbles out, silence of a held mouth, the gulp
    s = 5.2; b = buf(s)
    for t, d in ((0, -5), (1.1, -3), (2.3, -1)): put(b, water(rng, -9, 1.8), t, d); put(b, meat(rng, -10, .7), t, d - 2); put(b, bell_curve(bag(rng, 1.2, -8, -12), .4), t, d - 5); put(b, bp(plate(rng, -9, .7), 50, 700), t + .1, d - 5)
    for i, t in enumerate(np.concatenate([2.2 + 1.7 * np.linspace(0, 1, 14) ** 1.4])): put(b, glug(rng, 230 - 9 * i, .12 + .008 * i), t, -5 - .4 * i)
    put(b, sh(slurp(rng, .55, -12, 4), (0, .1), (.5, 1), (.55, 0)), 4.02, -3); put(b, glug(rng, 72, .42), 4.6, 3); put(b, meat(rng, -15, .6), 4.6, 2); put(b, bp(water(rng, -16, .6), 50, 900), 4.62, 0); return b
def a_freed(rng):   # a boot out of mud, but thirty tons: pop, tear, slaps falling back
    return lay(1.6, (glug(rng, 210, .12), 0, 0), (rags(rng, .55, -1), 0, -1), (water(rng, -3, 1.), .03, 0), (bell_curve(slurp(rng, .6, -8, 8), .3), 0, -2), (meat(rng, -4, .5), .5, -4), (meat(rng, -1, .4), .74, -8), (water(rng, 0, .7), .8, -10))
# ---- B: glass grows on armour
def b_caught(rng):  # glass claws bite: three clinks and a crunch, a note that tightens
    return lay(1.8, (glass(rng, 349, .8, .25), 0, 0), (plate(rng, 0, .5, 262), 0, -5), (glass(rng, 440, .6, .18), .13, -3), (glass(rng, 294, .8, .3), .24, -1), (ice(rng, -3, .4), .26, -4), (sh(bowed(glis(294, 554, 1.4), 1.4, rng, THICK[:4], .6), (0, 0), (1.1, 1), (1.4, 0)), .35, -3))
def b_climb(rng):   # crystals creep over steel: squeaks and ticks
    b = buf(V)
    for t in np.arange(0, V, 1.) + rng.uniform(-.25, .25, 10): d = rng.uniform(.5, 1.1); f = rng.uniform(350, 800); put(b, bell_curve(bowed(glis(f, f * rng.uniform(1.1, 1.5), d), d, rng, (1, 1.58, 2.32), 1.), .6), t, -2 - rng.uniform(0, 6), True)
    put(b, scatter(rng, V, times(rng, V, 17), crackle_glass, -14, 0, True, 40), 0, -5, True)
    for f, d in ((196, -9), (207, -11)): put(b, loop(bowed(f, V + 1.5, rng, (1, 1.58, 2.32), .5), V), 0, d, True)
    return b
def b_groan(rng):   # glass wedges pry the plates: it shrieks upwards, rivets ping, one plate cracks
    b = lay(3.4, (glass(rng, 220, 1.5, .4), 0, -2), (sh(bowed(glis(277, 698, 1.95), 1.95, rng, THICK[:5], 1.2), (0, .2), (1.8, 1), (1.95, 0)), .05, 3), (sh(hull(rng, 2., 4, 9), (0, .3), (1.9, 1), (2., 0)), 0, -7), (scatter(rng, 3.4, accel(20, 1.95), crackle_glass, -9, 0), 0, -5), (smash(rng, 1.3, 40, 900, 4500, -3, 220), 2.0, 2), (plate(rng, 0, .9, 233), 2.0, -2), (sh(bowed(330, 1.3, rng, THICK[:4], .8), (0, 1), (1.3, 0)), 2.05, -8))
    for t in (.6, 1.15, 1.6): put(b, ping(rng, 1250, .5, .12), t, -7)
    return b
def b_taken(rng):   # a glass coffin closes: engine heard through it goes dull, four panes slide shut, the lid at 4.6
    s = 5.2; e = tank(rng, 4.5, (0, 3), (2., 2), (3.4, -4), (4.4, -20)); q = np.clip(tt(4.5) / 3.6, 0, 1); b = lay(s, ((e * (1 - q) + bp(e, 200, 600) * q) * env(4.5, (0, 1), (3., .7), (4.3, 0)), 0, -7))
    for i, t in enumerate((0, 1.05, 2., 2.85, 3.55)): f = (220, 262, 311, 370, 440)[i]; put(b, glass(rng, f, 1.4, .5), t, -4 + .5 * i); put(b, ice(rng, -3, .3), t, -8); put(b, sh(bowed(glis(f * .8, f, .8), .8, rng, THICK[:4], .8), (0, 0), (.7, 1), (.8, 0)), max(t - .8, 0), -9 + i)
    put(b, scatter(rng, s, 3.6 + .95 * np.linspace(0, 1, 24) ** .6, crackle_glass, -8, 0), 0, -6); put(b, glass(rng, 131, .6, .5), 4.6, 5); put(b, plate(rng, -8, .6, 131), 4.6, 3); put(b, bowed(131, .5, rng) * np.exp(-tt(.5) / .2), 4.62, -2); return b
def b_freed(rng):   # the grip shatters; bright; splinters slide off
    return lay(1.6, (smash(rng, 1.5, 80, 1200, 5400, 0, 247), 0, 0), (glass(rng, 587, 1.4, .5), .01, -2), (glass(rng, 784, 1.2, .4), .07, -5), (shards(rng, 1.3, 50, 1400, 5000, 1.6, .06), .2, -7), (plate(rng, 3, .5, 349), .04, -7))
# ---- C: ants on a beetle
def tin(rng, semi=-4, s=.8, f=0): return lay(s, (bp(R(rng, "metal_tin_impacts_deep_*", semi - 3, s), 120, 4000), 0, 0), (R(rng, "bullet_impact_wood_heavy_*", semi, min(s, .3)), 0, -5))
def on_steel(rng): return lay(.12, (chitin(rng, 900, 2600, .008), 0, 0), (ring_modes(rng.uniform(420, 700), .12, rng, .007, (1, 1.62, 2.41), .6), 0, -7))
def c_caught(rng):  # one big leg hooks, then dozens land on the hull
    return lay(1.8, (tin(rng, 2, .5, 330), 0, 0), (R(rng, "S_KU_Crush_FenceWood_*", -4, .3, .5), 0, -2), (scatter(rng, 1.8, .05 + 1.6 * rng.beta(1, 1.5, 70), on_steel, -11, 0), 0, 0), (sh(stridulate(rng, 1., glis(50, 130, 1.), (900, 1600, 2500), 11), (0, 0), (.9, 1), (1., 0)), .6, -7))
def c_climb(rng):   # they run over the armour in troops, stop, tap to find a gap
    b = buf(V); g = lambda t: 26 * (.12 + max(0, np.sin(TAU * t * 5 / V)) ** 1.5 + .6 * max(0, np.sin(TAU * t * 7 / V + 2)) ** 2); put(b, scatter(rng, V, times(rng, V, g), on_steel, -10, 0, True, 40), 0, 0, True)
    for t in (.9, 2.7, 4.6, 6.2, 8.4): put(b, clicks(rng, (0, .11, .22) if rng.random() < .6 else (0, .1), .5, lambda r: tin(r, 6, .15, 520), .1), t, -4, True)
    put(b, bp(loop(stridulate(rng, V + 1.5, 21, (700, 1300), 8), V), 400, 2500), 0, -16, True); put(b, rumble(rng, V, 350, 1600), 0, -25, True); return b
def c_groan(rng):   # they saw: strokes to and fro, faster, a plate falls off
    b = buf(3.4); t, g = 0., .34
    while t < 1.95: put(b, bell_curve(stridulate(rng, g * .9, 34, (1050, 1700, 2600), 5), .4, .7), t, -7 + 2 * t); put(b, bell_curve(bp(k.pitched(k.raw("knife_cutting_metal_03")[int(rng.uniform(0, 4) * SR):][: int(g * SR)], -9), 400, 4000), .4), t, -3 + 2 * t); t += g; g *= .88
    put(b, tin(rng, -1, 1.2, 290), 2., 1); put(b, tin(rng, 2, .8, 390), 2.36, -2); put(b, tin(rng, 3, .6, 410), 2.58, -6); put(b, scatter(rng, 3.4, 2.05 + 1.3 * rng.beta(1, 1.3, 40), on_steel, -9, 0), 0, -3); return b
def c_taken(rng):   # the running grows to a roar of legs, engine chokes under it, all stop at once: one bite
    s = 5.2; r = lambda t: 8 + 62 * (t / 4.4) ** 1.8; b = lay(s, (scatter(rng, 4.42, times(rng, 4.42, r), on_steel, -9, 0, gain=lambda t: -8 + 1.9 * t), 0, 0), (sh(stridulate(rng, 4.42, glis(26, 150, 4.42), (800, 1450, 2300), 10), (0, .1), (4.3, 1), (4.42, 0)), 0, -5), (tank(rng, 3.8, (0, 6), (1.5, 4), (3.8, -14)) * env(3.8, (0, 1), (1.2, .9), (1.3, .2), (1.6, .8), (2.2, .7), (2.3, .15), (2.7, .5), (3.8, 0)), 0, -6))
    put(b, tin(rng, -3, .6, 210), 4.6, 5); put(b, R(rng, "S_KU_Crush_FenceWood_*", -6, .5, .5), 4.6, 4); put(b, shell(rng, 180, .5), 4.6, 4); return b
def c_freed(rng):   # hooks break, hard bodies drop off the hull and bounce away
    b = lay(1.6, (R(rng, "bone_break_neck_snap_crack_*", 0, .3, .5), 0, 0), (tin(rng, 5, .3), .01, -3), (sh(stridulate(rng, .55, glis(120, 40, .55), (900, 1500, 2300), 11), (0, 1), (.55, 0)), .03, -5))
    for j in range(9):
        t, g, f = .1 + .07 * j, rng.uniform(.15, .3), rng.uniform(450, 1100)
        while g > .025 and t < 1.5: put(b, lay(.12, (chitin(rng, f, 1.06 * f, .014), 0, 0), (ring_modes(f * .7, .12, rng, .012, (1, 1.62, 2.41), .6), 0, -5)), t, -2 - 9 * t); t += g; g *= .72
    return b
# ---- D: heard as in a submarine that goes too deep
def deep(x, rng, dec=.8, share=.3): return space(x, rng, dec, share, 60, 1500)
def d_caught(rng):  # something bumps the hull from below, the hull hums, it growls
    return deep(lay(1.8, (boom(rng, 76, 1.2, .2), 0, 0), (bp(plate(rng, -8, 1.2, 110), 60, 900), 0, -2), (sh(moan(rng, 1.4, ((0, 58), (.6, 87), (1.4, 62)), .82, 1.3, 14), (0, 0), (.5, 1), (1.4, 0)), .3, -2)), rng, .6)
def d_climb(rng):   # it leans on the hull: slow swells of pressure, a purr that goes round
    b = buf(V); g = swell(V, 5., (0, .25), (1.7, 1), (3., .4), (3.9, .7), (5., .25)); put(b, bp(loop(tape(k.raw("metal_low_creaking_ship_structure_loop"), V + 1.5, (0, 2), (V + 1.5, 2)), V), 90, 1000), 0, 0, True); put(b, loop(moan(rng, V + 1.5, ((0, 49), (3, 55), (6, 46), (V + 1.5, 49)), .86, 1.6, 16), V) * g, 0, -1, True); put(b, loop(lung(rng, V + 1.5, ((0, 260), (4, 520), (V + 1.5, 260))), V) * g, 0, -11, True); return space(b, rng, .8, .25, 60, 1200, True)
def d_groan(rng):   # depth gauge past red: hull sings down and up, bursts inward at 2.0
    return deep(lay(3.4, (sh(bp(hull(rng, 2., -5, 3), 60, 1400), (0, .4), (1.9, 1), (2., 0)), 0, 0), (sh(moan(rng, 2., ((0, 52), (1., 69), (2., 147)), .8, 1., 14), (0, 0), (1.9, 1), (2., 0)), 0, -2), (boom(rng, 62, 1.4, .25), 2., 3), (bp(plate(rng, -10, 1.2, 98), 50, 900), 2.01, 0), (sh(lung(rng, 1.2, ((0, 900), (1.2, 250))), (0, 1), (1.2, 0)), 2.02, -7)), rng, .7)
def d_taken(rng):   # a roar rises round it, sinks past it, the hull knocks twice, stillness, a swallow far down
    s = 5.2; b = deep(lay(s, (sh(moan(rng, 3.8, ((0, 65), (.9, 131), (1.7, 117), (3.8, 40)), .82, 1.2, 15), (0, 0), (.6, 1), (2.2, .9), (3.8, 0)), 0, 0), (sh(bp(hull(rng, 3.4, 1, -10), 60, 1100), (0, .5), (1., 1), (3.4, 0)), .1, -4), (sh(lung(rng, 3.6, ((0, 500), (1., 1000), (3.6, 160))), (0, 0), (.9, 1), (3.6, 0)), 0, -8), (boom(rng, 70, .8, .12), 2.3, -3), (boom(rng, 60, .8, .12), 3.2, -5)), rng, .9)
    b *= env(s, (0, 1), (3.9, 1), (4.5, .25), (s, .2)); put(b, boom(rng, 42, .6, .3), 4.6, 4); put(b, sh(moan(rng, .55, ((0, 156), (.16, 73), (.55, 46)), .8, .5, 12), (0, 0), (.02, 1), (.55, .2)), 4.6, 3); return b
def d_freed(rng):   # breaks the surface: water falls off, one great breath
    return deep(lay(1.6, (boom(rng, 130, .5, .07), 0, 0), (sh(moan(rng, .7, ((0, 87), (.2, 262), (.7, 330)), .55, .4), (0, 0), (.03, 1), (.7, 0)), 0, -1), (sh(moan(rng, 1.2, ((0, 330), (.3, 415), (1.2, 196)), .5, .1), (0, 0), (.1, 1), (1.2, 0)), .4, -2), (sh(lung(rng, 1.4, ((0, 700), (.25, 2100), (1.4, 700))), (0, .5), (.1, 1), (1.4, 0)), .03, -11)), rng, .5)
# ---- E: told by the crew
def track(rng, b, ts, db):
    for t in ts: put(b, bp(R(rng, "metal_tin_impacts_soft_*", -3, .15), 250, 3500), t, db); put(b, ping(rng, 930, .1, .02), t, db - 5)
def shout(rng, s, semi=0): return radio(cry(rng, s, semi), 450, 2600, 3)
def e_caught(rng):  # jammed tracks: motor revs up and is held, clanks stop dead, someone shouts over the radio
    b = lay(1.8, (plate(rng, 0, .7, 200), 0, 0), (R(rng, "metal_scrape_deep_grind_squeak_0[24]", 0, .9, .4), .02, -2), (tank(rng, 1.7, (0, 0), (.25, -7), (.8, 6), (1.7, -5)) * env(1.7, (0, .8), (.8, 1), (1.7, 0)), 0, -1), (shout(rng, .75, -2), .75, -4)); track(rng, b, (.09, .2, .36, .6), -5); return b
def knocks(rng, n, f=340): return clicks(rng, np.arange(n) * .24, .24 * n + .2, lambda r: plate(r, 3, .3, f), .1)
def e_climb(rng):   # inside: motor labours in waves, knocking on the hatch, radio hisses for help
    b = buf(V); m = loop(tank(rng, V + 1.5, *[(i * 1.25, (0, 4)[i % 2]) for i in range(10)], name="S_TankEngine_MediumIdle_1"), V) * swell(V, 2.5, (0, .7), (1.2, 1), (2.5, .7)); put(b, m, 0, -5, True)
    for t, n in ((1.1, 3), (4.3, 4), (7.6, 3)): put(b, knocks(rng, n), t, 2, True)
    st = radio(loop(tape(k.raw("S_BerlinSpot_RadioStatic"), V + 1.5, (0, -2), (V + 1.5, -2), start=2), V), 500, 2600, 2); put(b, st * swell(V, V, (0, .3), (2.4, 1), (4., .2), (5.6, 1), (7.2, .2), (8.9, .9), (V, .3)), 0, -7, True)
    for t in (2.5, 5.8, 8.7): put(b, radio(tape(k.pick(rng, "RunOverScream_Male_0[35]"), .7, (0, -5), (.7, -8)), 500, 1900, 2), t, -10, True)
    return b
def e_groan(rng):   # they knock faster, the motor is pushed under, plate buckles at 2.0, breath held
    b = lay(3.4, (sh(hull(rng, 2.1, 1, 7), (0, .5), (1.9, 1), (2.1, 0)), 0, -1), (tank(rng, 3.2, (0, 6), (1.2, 2), (2., -4), (2.4, 5), (3.2, -12)) * env(3.2, (0, .8), (1.9, 1), (2., .2), (2.4, .9), (3.2, 0)), 0, -3), (knocks(rng, 3), .25, -4), (plate(rng, -4, 1.3, 185), 2., 3), (R(rng, "S_KU_Crush_ScrapMetal_*", -4, .8, .5), 2., 0), (shout(rng, .8, -1), 2.45, -5))
    for t in (1.1, 1.25, 1.4, 1.53, 1.65, 1.76): put(b, plate(rng, 3, .25, 340), t, -5)
    return b
def e_taken(rng):   # motor dies, last call on the radio is cut by the gulp; before it, the thing repeats the call, wrong
    s = 5.2; m = tank(rng, 2.5, (0, 5), (.8, 2), (2.5, -26)) * env(2.5, (0, 1), (.7, 1), (.8, .25), (1., .9), (1.6, .7), (1.7, .2), (1.9, .6), (2.5, 0)); c = cry(rng, 1.3, -1)
    b = lay(s, (plate(rng, -4, .9, 185), 0, -1), (m, 0, -1), (sh(hull(rng, 4.4, 3, -7), (0, .4), (2., 1), (4.4, .1)), 0, -5), (radio(c, 450, 2500, 3), 1.25, -1), (R(rng, "metal_tin_impacts_wobble_bend_*", -4, .8), 2.3, -2), (plate(rng, -5, .7, 160), 3.0, -3), (sh(talk(tape(c, 1.45, (0, -9), (1.45, -12)), osc(glis(98, 78, 1.45), "saw"), 20), (0, 0), (.1, 1), (1.4, .9), (1.45, 0)), 3.1, 0))
    b *= env(s, (0, 1), (4.52, 1), (4.57, .05), (s, .05)); put(b, plate(rng, -10, .6, 120), 4.6, 4); put(b, church(rng, 98, .6, .4), 4.6, 2); put(b, radio(rng.normal(0, 1, int(.12 * SR))), 4.6, -4); return b
def e_freed(rng):   # steel tears free, motor roars up, tracks catch
    b = lay(1.6, (plate(rng, 3, .6, 294), 0, 0), (R(rng, "S_KU_Crush_ScrapMetal_*", 1, .5, .5), 0, -2), (tank(rng, 1.6, (0, -4), (.5, 9), (1., 7), (1.6, 11)) * env(1.6, (0, .4), (.4, 1), (1.6, .8)), 0, 0)); track(rng, b, .45 + np.cumsum(np.geomspace(.16, .07, 11)) - .16, -5); return b
def accel(n, end, p=.6): return end * np.linspace(0, 1, n) ** p

_ = lambda *a: dict(zip(("name", "line", "made", "slots"), a))
D = {"vehicle": fam({
    "A": _("Mouth of meat", "Wet hands slap on the hull, suckers climb, muscle squeezes three times, it folds over the tank and gulps.", "flesh hits, water, sludge, sacks, bow strings, drums", dict(caught=a_caught, climb=a_climb, groan=a_groan, taken=a_taken, freed=a_freed)),
    "B": _("Glass coffin", "Glass claws clink shut, crystals squeak over the armour and pry it open, and panes close round the engine until the lid falls.", "struck and rubbed glass, ice cracks, plates, tank engine", dict(caught=b_caught, climb=b_climb, groan=b_groan, taken=b_taken, freed=b_freed)),
    "C": _("Ants on a beetle", "Dozens of hard legs land and run over the steel, tap for a gap, saw a plate off, swell to a roar, stop at once and bite.", "leg taps on steel, tin and wood hits, a rasp, sawing, tank engine", dict(caught=c_caught, climb=c_climb, groan=c_groan, taken=c_taken, freed=c_freed)),
    "D": _("Too deep", "As in a submarine: a bump from below, a purr that leans on the hull, a hull that gives, and a swallow far down.", "ship hull, booms, gliding animal voice, breath", dict(caught=d_caught, climb=d_climb, groan=d_groan, taken=d_taken, freed=d_freed)),
    "E": _("The crew's story", "Tracks jam, the crew knocks on the hatch and calls on the radio; at the end the thing repeats their last cry before it shuts.", "tank engines, plates, radio, screams, hull creaks", dict(caught=e_caught, climb=e_climb, groan=e_groan, taken=e_taken, freed=e_freed))}, A=(50, 1050, 1.2), D=(38, 1200, 1.1), E=(260, 5500, 1.4), C=(300, 2700, 1.5), B=(300, 9000, 1.6))}
