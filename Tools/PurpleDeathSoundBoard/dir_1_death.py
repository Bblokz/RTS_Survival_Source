from dir_1_base import *

def crumble(rng, s, a, b, n, make, late=1.): return scatter(rng, s, a + (b - a) * np.sort(rng.beta(1, late, n)), make, -12, 0, gain=lambda t: -11 * max(t - a, 0) / (b - a))
def slow_ticks(a, g, r, end):
    """Moments that come slower and slower."""
    t = []
    while a < end: t.append(a); a += g; g *= r
    return np.array(t)
# ---- A: it loses its water, sinks in three heaps, dries as mud and reeds
def husk(rng): return bp(R(rng, str(rng.choice(["S_KU_Crush_Reeds_*", "footstep_gravel_slide_*", "S_Cactus_Destroyed*"])), rng.uniform(-6, 0), rng.uniform(.03, .09), .4), 300, 4000)
def a_die(rng):
    s = 9.; b = lay(s, (rags(rng, 1., -4), 0, -5), (water(rng, -9, 2.), 0, -2), (meat(rng, -11, .8), 0, -3), (bag(rng, 1.6, -9, -15), .7, -9), (meat(rng, -14, .9), 1.15, -1), (water(rng, -12, 2.), 1.15, -5), (bag(rng, 1.8, -11, -17), 2.4, -7), (meat(rng, -16, 1.), 2.9, -3), (sh(slurp(rng, 3.6, -5, -20), (0, .2), (1., 1), (3.6, 0)), 2.2, -10))
    for i, t in enumerate(slow_ticks(2.9, .2, 1.17, 6.)): put(b, glug(rng, 170 - 8 * i, .2 + .01 * i), t, -5 - .7 * i)
    put(b, sh(rope(rng, 2.6, -9, -14), (0, 0), (.5, 1), (2.6, 0)), 5.6, -13); put(b, crumble(rng, s, 5.4, 8.8, 60, husk, 1.3), 0, -10); return b
def a_mdie(rng):
    s = 12.; b = lay(s, (rags(rng, 1.4, -8), 0, -4), (water(rng, -14, 3.), 0, 0), (meat(rng, -15, 1.), 0, -2), (sh(slurp(rng, 5., -8, -22), (0, .2), (1., 1), (5., 0)), 1., -11))
    for t, d in ((1.4, -3), (2.7, -1), (4.4, 0), (5.1, -5)): put(b, meat(rng, -17, 1.1), t, d); put(b, water(rng, -13, 2.), t + .02, d - 3); put(b, bag(rng, 1.4, -12, -18), t - .6, d - 6)
    for i, t in enumerate(slow_ticks(4.8, .24, 1.15, 8.6)): put(b, glug(rng, 130 - 5 * i, .26 + .012 * i), t, -4 - .6 * i)
    put(b, sh(rope(rng, 3.4, -13, -18), (0, 0), (.6, 1), (3.4, 0)), 7.8, -12); put(b, crumble(rng, s, 7.8, 11.8, 90, husk, 1.3), 0, -9); return b
# ---- B: a glass body cracks from top to bottom, falls, and its last note cools down
def b_die(rng):
    s = 9.; b = lay(s, (glass(rng, 247, 3., .9), 0, 0), (R(rng, "footstep_ice_crack_spilt_01_long", -3, 1.5, .3), .02, -7), (scatter(rng, s, .1 + 1.3 * np.linspace(0, 1, 26) ** .55, crackle_glass, -8, 0), 0, -12), (smash(rng, 3., 110, 700, 4200, -5, 104), 1.5, 0), (boom(rng, 78, 1., .16), 1.5, -5), (smash(rng, 2., 60, 900, 4600, -2, 156), 2.35, -4), (shards(rng, 3.4, 80, 900, 4200, 2., .09), 2.4, -8))
    for f, d in ((494, -2), (370, -3), (294, -4)): put(b, sh(bowed(glis(f, f / 2, 5.), 5., rng, (1, 1.58, 2.32), .15), (0, 0), (.6, 1), (2., .8), (5., 0)), 1.6 + rng.uniform(0, .3), d - 3)
    put(b, scatter(rng, s, slow_ticks(5.8, .09, 1.13, 8.8), lambda r: glass(r, r.uniform(600, 2100), .4, .05), -10, 0, gain=lambda t: -3 * (t - 5.8)), 0, -10); return space(b, rng, .6, .15)
def b_mdie(rng):
    s = 12.; b = lay(s, (glass(rng, 165, 4., 1.3), 0, 0), (boom(rng, 60, 1.4, .25), 0, -4), (scatter(rng, s, .1 + 2.2 * np.linspace(0, 1, 40) ** .5, crackle_glass, -8, 0), 0, -12))
    for t, f, d in ((1.2, 117, -5), (2.4, 82, 0), (3.3, 131, -4), (4.6, 98, -2), (5.3, 165, -7)): put(b, smash(rng, 3., 90, 600, 4000, -8, f), t, d); put(b, boom(rng, 70, .9, .14), t, d - 6)
    put(b, shards(rng, 5., 120, 800, 4000, 1.6, .1), 2.6, -9)
    for f, t, d in ((392, 2.4, 0), (294, 2.6, -1), (247, 4.6, -1), (196, 4.8, -2)): put(b, sh(bowed(glis(f, f / 2, 5.6), 5.6, rng, (1, 1.58, 2.32), .15), (0, 0), (.6, 1), (2.6, .8), (5.6, 0)), t, d - 3)
    put(b, scatter(rng, s, slow_ticks(8.6, .1, 1.12, 11.8), lambda r: glass(r, r.uniform(450, 1800), .5, .07), -10, 0, gain=lambda t: -3 * (t - 8.6)), 0, -10); return space(b, rng, 1., .2)
# ---- C: panic in the shell; the common beat falls apart; bodies rain down; one leg still scratches
def hard(rng): return lay(.16, (bigleg(rng), 0, 0), (chitin(rng, 700, 1600, .015), 0, -3))
def c_die(rng):
    s = 9.; b = lay(s, (shell(rng, 210, .5), 0, 0), (R(rng, "S_KU_Crush_FenceWood_*", -4, .3, .5), 0, -2), (sh(ratchet(rng, 2.3, ((0, 55), (1.4, 38), (2.3, 15)), hard), (0, 1), (1.6, .8), (2.3, .5)), .12, -2), (sh(stridulate(rng, 2.6, glis(170, 38, 2.6), (850, 1500, 2300), 10), (0, 0), (.05, 1), (1.4, .8), (2.6, 0)), .1, -10), (scatter(rng, s, 2.2 + 3.2 * rng.beta(1.6, 2.4, 95), hard, -12, 0), 0, -1), (shell(rng, 170, .5), 2.5, -2), (shell(rng, 145, .5), 3.3, -3))
    put(b, scatter(rng, s, slow_ticks(5.3, .07, 1.11, 8.7), leg, -5, 0, gain=lambda t: -3 * (t - 5.3)), 0, -8); put(b, crumble(rng, s, 5.6, 8.8, 45, lambda r: k.pitched(husk(r), 4)), 0, -13); return b
def c_mdie(rng):
    s = 12.; b = lay(s, (shell(rng, 130, .8), 0, 0), (R(rng, "S_KU_Crush_FenceWood_*", -9, .6, .5), 0, -2), (sh(stridulate(rng, 4., glis(120, 21, 4.), (560, 1050, 1800), 10), (0, 0), (.05, 1), (2.4, .8), (4., 0)), .1, -9))
    for t, d, r in ((.15, 1.5, 48), (1.8, 1.3, 34), (3.3, 1.2, 22)): put(b, sh(ratchet(rng, d, ((0, r), (d, r * .4)), hard), (0, 1), (d, .3)), t, -2)
    put(b, scatter(rng, s, 3.8 + 4. * rng.beta(1.5, 2.6, 190), hard, -12, 0), 0, 0)
    for t, f, d in ((4.1, 105, 0), (4.9, 140, -3), (5.9, 92, -2)): put(b, shell(rng, f, .8), t, d)
    put(b, sh(wings(rng, 4., 12, 90, 170), (0, 0), (.6, 1), (4., 0)), 3.8, -12); put(b, scatter(rng, s, slow_ticks(7.8, .08, 1.11, 11.7), leg, -5, 0, gain=lambda t: -3 * (t - 7.8)), 0, -7); put(b, crumble(rng, s, 8., 11.8, 60, lambda r: k.pitched(husk(r), 4)), 0, -12); return b
# ---- D: the last call; the body lands; the last air; far away another one answers; bones dry
def bones(rng): return bp(R(rng, str(rng.choice(["bone_break_neck_snap_crack_*", "bullet_impact_wood_light_*"])), rng.uniform(-12, -5), rng.uniform(.05, .14), .4), 150, 2400)
def d_die(rng):
    s = 9.; b = lay(s, (boom(rng, 66, 1.2, .2), 0, -4), (sh(moan(rng, 4.2, ((0, 150), (.35, 262), (1.2, 233), (2.2, 165), (4.2, 49)), .7, .7, 12), (0, 0), (.06, 1), (2., .85), (4.2, 0)), .02, 0), (boom(rng, 44, 2.6, .5), 3.6, 0), (rumble(rng, 2.4, 40, 300) * np.exp(-tt(2.4) / .7), 3.6, -7), (sh(lung(rng, 3., ((0, 900), (3., 170)), (150, 330, 700)), (0, 0), (.3, 1), (3., 0)), 3.8, -6))
    b = space(b, rng, 1.3, .35); put(b, far(sh(moan(rng, 1.5, ((0, 92), (.5, 123), (1.5, 82))), (0, 0), (.4, 1), (1.5, 0)), rng), 6.3, -17); put(b, scatter(rng, s, slow_ticks(5.8, .1, 1.1, 8.7), bones, -9, 0), 0, -11); return b
def d_mdie(rng):
    s = 12.; b = lay(s, (boom(rng, 50, 1.8, .35), 0, -3), (sh(moan(rng, 3., ((0, 82), (.5, 185), (1.4, 165), (3., 98)), .76, 1., 14), (0, 0), (.08, 1), (2., .8), (3., .1)), .02, 0), (sh(moan(rng, 3.4, ((0, 98), (.6, 139), (3.4, 36)), .8, 1., 15), (0, .1), (.4, 1), (3.4, 0)), 2.9, -1), (boom(rng, 38, 3., .7), 5.8, 1), (cut(on(k.pitched(k.raw("thunder_lightning_strike_rumble_05"), -7), .5), 3.5, .002, 2.5), 5.8, -5), (sh(lung(rng, 3.6, ((0, 700), (3.6, 130)), (120, 270, 600)), (0, 0), (.4, 1), (3.6, 0)), 6., -7))
    b = space(b, rng, 1.8, .4); put(b, scatter(rng, s, slow_ticks(8.6, .11, 1.1, 11.8), bones, -9, 0), 0, -10)
    for t, f, d in ((8.4, 87, -15), (9.7, 65, -17)): put(b, far(np.pad(sh(moan(rng, 1.4, ((0, f), (.5, f * 1.33), (1.4, f * .9))), (0, 0), (.4, 1), (1.4, 0)), (0, SR)), rng), t, d)
    return b
# ---- E: everything it stole lets go: engine stalls, siren runs down, bell drops, the voices breathe out together
def tink(rng): return ping(rng, rng.uniform(700, 2600), .2, .03)
def freed(rng, s, notes): return sh(men(rng, s, notes, ((300, 700, 2200), (600, 1000, 2400), (680, 1080, 2500)), 0, .08), (0, 0), (.9, 1), (s * .6, .8), (s, 0))
def e_die(rng):
    s = 9.; b = lay(s, (steel(rng, -4, 1.2), 0, 0), (sh(siren(rng, 3.6, (0, 480), (3.6, 60)), (0, 1), (2.4, .7), (3.6, 0)), 0, -2), (motor(rng, 2.6, (0, 5), (1.2, -3), (2.6, -22)) * env(2.6, (0, 1), (1.5, .9), (2.6, 0)), 0, -11), (church(rng, 185, 3.5, 1.2), 2.5, 0), (steel(rng, -8, 1.2), 2.5, -4), (church(rng, 185, 2., .6), 3.15, -7), (church(rng, 185, 1.5, .4), 3.5, -11), (freed(rng, 3.6, (98, 147, 185, 196)), 2.9, -4))
    put(b, scatter(rng, s, slow_ticks(5.7, .1, 1.12, 8.8), tink, -9, 0, gain=lambda t: -3 * (t - 5.7)), 0, -9); put(b, crumble(rng, s, 5.8, 8.9, 26, lambda r: bp(R(r, "S_KU_Crush_ScrapMetal_*", -3, .06, .5), 400, 4500)), 0, -13); return space(b, rng, .8, .2)
def e_mdie(rng):
    s = 12.; b = lay(s, (steel(rng, -9, 1.6), 0, 0), (sh(siren(rng, 5.6, (0, 415), (.6, 480), (5.6, 50)), (0, .6), (.5, 1), (4., .7), (5.6, 0)), 0, -3), (motor(rng, 4.4, (0, 0), (2., -4), (4.4, -26), name="S_KingTiger_Idle") * .5 * env(4.4, (0, 1), (1.4, .9), (1.5, .3), (1.7, .9), (2.6, .8), (2.7, .2), (2.9, .7), (4.4, 0)), 0, -9))
    for t, f, d in ((3.4, 165, 0), (4.7, 123, 0), (5.2, 165, -6), (5.9, 123, -8)): put(b, church(rng, f, 4., 1.6), t, d); put(b, steel(rng, -11, 1.2), t, d - 6)
    put(b, R(rng, "MetalDebrisCollapse_5", -7, 4., .3), 4.7, -9); put(b, freed(rng, 4.4, (73.5, 110, 147, 185, 220)), 4.9, -2)
    put(b, scatter(rng, s, slow_ticks(8.6, .11, 1.12, 11.8), tink, -9, 0, gain=lambda t: -3 * (t - 8.6)), 0, -9); put(b, crumble(rng, s, 8.6, 11.8, 30, lambda r: bp(R(r, "S_KU_Crush_ScrapMetal_*", -5, .07, .5), 400, 4500)), 0, -12); return space(b, rng, 1.2, .25)

# ================================================================ cover: quiet beds
C, W = 10., 16.
def two(*pts): return swell(W, 8., *pts)
def a_crawl(rng):   # wet hide drawn over the ground, tiny suckers
    b = buf(C); x = np.concatenate([k.pick(rng, "foley_sports_bag_movements_*") for _ in range(6)]); put(b, bp(grains(x, rng, C, .35, 9, 1, (-15, -9), True), 80, 1200), 0, 0, True)
    put(b, bp(loop(sludge(rng, C + 1.5, -3), C), 70, 900), 0, -5, True); put(b, scatter(rng, C, times(rng, C, 7), lambda r: bp(k.fade(R(r, "bullet_impact_mud_*", r.uniform(-8, 0), .12), .02, .06), 150, 1500), -10, 0, True, 20), 0, -10, True); return b
def b_crawl(rng):   # frost that grows: thousands of tiny brittle ticks over a faint rim note
    b = buf(C); put(b, scatter(rng, C, times(rng, C, 75), lambda r: decay(crackle_glass(r), .012), -20, 0, True, 40), 0, 0, True)
    for f in (311, 466): put(b, loop(bowed(f, C + 1.5, rng, (1, 1.58, 2.32), .1), C) * (.35 + .65 * swell(C, C, (0, f % 2), (5, 1 - f % 2), (10, f % 2))), 0, -13, True)
    return b
def c_crawl(rng):   # rain of small legs on wood, it moves in slow waves
    g = swell(C, C, *[(i * C / 8, v) for i, v in enumerate((.45, 1, .5, .85, .4, 1, .6, .9, .45))]); b = buf(C); put(b, scatter(rng, C, times(rng, C, 120), lambda r: decay(bp(R(r, "bullet_impact_wood_light_*", r.uniform(-4, 7), .05), 500, 3200), .012), -16, 0, True, 40) * g, 0, 0, True); return b
def d_crawl(rng):   # deep under it something shifts its weight
    b = buf(C); put(b, bp(loop(tape(k.raw("S_GH_ChimneyMoan_Loop"), C + 1.5, (0, 9), (C + 1.5, 9), start=rng.uniform(4, 40)), C), 40, 500), 0, 0, True); put(b, loop(moan(rng, C + 1.5, ((0, 73), (3, 82), (6, 69), (C + 1.5, 73)), .72, .3, 10), C), 0, -3, True); put(b, loop(lung(rng, C + 1.5, ((0, 240), (5, 400), (C + 1.5, 240))), C), 0, -12, True); return b
def e_crawl(rng):   # cables and scrap dragged along; a far radio mutters in it
    b = buf(C); x = np.concatenate([k.pick(rng, "metal_scrape_deep_grind_squeak_*") for _ in range(4)] + [k.pick(rng, "metal_low_creak_squeak_*") for _ in range(3)]); put(b, bp(grains(x, rng, C, .5, 6, 1, (-9, -3), True), 200, 2600), 0, 0, True)
    r = radio(loop(tape(k.raw("S_BerlinSpot_TowerChatter"), C + 1.5, (0, -5), (C + 1.5, -5), start=3), C), 450, 1500, 2); put(b, r * (.5 + .5 * smooth(rng, len(b), .1, .6)), 0, -9, True); put(b, bp(loop(tape(k.raw("S_BerlinSpot_PowerArc"), C + 1.5, (0, -24), (C + 1.5, -24)), C), 200, 1800), 0, -11, True); return b
def a_br(rng):      # folds of hide open one by one, then the air leaks out through a wet slit that flutters
    b = buf(W); fold = lambda r: bp(R(r, "foley_object_grab_pickup_rough_*", r.uniform(-12, -7), .22, .4), 150, 2200)
    for i in range(2):
        for j in range(11): put(b, fold(rng), 8 * i + .25 + .27 * j + rng.uniform(-.04, .04), -9 + 7 * np.sin(np.pi * (j + 1) / 12) - rng.uniform(0, 3), True)
        x = hiss(rng, 3.2, ((0, 900), (3.2, 420)), .4) * np.clip(np.sin(TAU * np.cumsum(np.interp(tt(3.2), (0, 3.2), (15, 6)) * (1 + .15 * smooth(rng, len(tt(3.2)), 1, 6))) / SR) + .5, .08, 1.5); put(b, sh(x, (0, 0), (.5, 1), (1.6, .7), (3.2, 0)), 8 * i + 3.9, 0, True); put(b, sh(slurp(rng, 2.6, -8, -15), (0, 0), (.6, 1), (2.6, 0)), 8 * i + 4., -5, True)
    put(b, bp(loop(sludge(rng, W + 1.5, 3), W), 150, 1200), 0, -14, True); return b
def b_br(rng):      # wine glasses: one chord comes, another goes
    b = buf(W)
    for f, a, d in ((220, 0, 0), (330, 0, -3), (392, 0, -7), (196, 1, 0), (294, 1, -3), (349, 1, -7)): x = loop(bowed(f, W + 1.5, rng, (1, 1.58, 2.32), .12), W); put(b, x * (two((0, .05), (2.6, 1), (4.6, .1), (8, .05)) if a == 0 else two((0, .1), (2.6, .05), (5.2, 1), (7.6, .1), (8, .1))), 0, d - 1, True)
    return space(b, rng, 1.5, .4, 100, 3000, True)
def c_br(rng):      # a meadow of crickets that breathes, low and far
    b = buf(W)
    for r, d in ((34, 0), (41, -2), (27, -3)): x = loop(stridulate(rng, W + 1.5, r, (620 * r / 30, 1150, 1900), 12), W); put(b, x * two((0, .08), (2.4 + r / 60, 1), (4.6, .5), (6.6, .1), (8, .08)), 0, d, True)
    return space(bp(b, 200, 2200), rng, .8, .5, 200, 2200, True)
def d_br(rng):      # a sleeping giant: in through the nose, a held moment, out with a low voice
    b = buf(W)
    for i in range(2): put(b, sh(lung(rng, 3., ((0, 380), (3., 820))), (0, 0), (1.6, 1), (3., 0)), 8 * i + .1, -5, True); put(b, sh(lung(rng, 4.2, ((0, 620), (4.2, 200)), (150, 330, 700)), (0, 0), (.7, 1), (4.2, 0)), 8 * i + 3.4, -1, True); put(b, sh(moan(rng, 4., ((0, 87), (.9, 98), (4., (62, 65)[i])), .74, .3), (0, 0), (.8, 1), (4., 0)), 8 * i + 3.5, -2, True)
    put(b, rumble(rng, W, 50, 260), 0, -19, True); return space(b, rng, 1.4, .35, 60, 1500, True)
def e_br(rng):      # an iron lung and a gas mask: valve, air in, valve, air out
    b = buf(W); m = k.raw("SW_GasMask")
    for i in range(2):
        a = tape(m, 3., (0, -7), (3., -5), start=rng.uniform(1, 5)); c = tape(m, 3.6, (0, -9), (3.6, -13), start=rng.uniform(7, 11))
        put(b, sh(pd.unit(bp(hiss(rng, 3., ((0, 900), (3., 1700)), .35), 300, 3000)) + .8 * bp(a, 200, 2600), (0, 0), (.3, .8), (2., 1), (3., 0)), 8 * i + .15, -2, True); put(b, sh(pd.unit(hiss(rng, 3.6, ((0, 1300), (3.6, 500)), .35)) + .8 * bp(c, 150, 2200), (0, 0), (.2, 1), (3.6, 0)), 8 * i + 3.8, 0, True)
        for t, d in ((.05, -13), (3.6, -11)): put(b, bp(R(rng, "metal_tin_impacts_soft_*", -7, .3), 200, 2000), 8 * i + t, d, True)
    put(b, bp(loop(motor(rng, W + 1.5, (0, -7), name="background_hum_engine_motor_ambience_02"), W), 100, 900), 0, -12, True); return b

_ = lambda *a: dict(zip(("name", "line", "made", "slots"), a))
D = {"nest_death": fam({
    "A": _("Runs empty", "It rips, sinks down in heavy wet heaps, gurgles out slower and slower, and dries with the crackle of old reeds.", "flesh hits, water, sacks, bubbles, reeds and gravel", dict(nest=a_die, mother=a_mdie)),
    "B": _("Cathedral window", "A crack runs down, the whole glass body falls, a clear chord sinks away and the last pieces tick as they cool.", "struck, rubbed and shattering glass, ice", dict(nest=b_die, mother=b_mdie)),
    "C": _("The beat falls apart", "The rattling panics, loses its common rhythm, hard bodies rain down, and one last leg scratches slower and slower.", "leg taps, a rasp, hollow wood, breaking fences", dict(nest=c_die, mother=c_mdie)),
    "D": _("Last call", "One long call falls from high to very low, the body lands, the air goes out, and far away another one answers.", "gliding animal voice, booms, breath, bones", dict(nest=d_die, mother=d_mdie)),
    "E": _("Everything let go", "The engine stalls, a siren runs down, a bell drops, and all the stolen voices breathe out together.", "siren, tank engine, church bells, throats, cooling steel", dict(nest=e_die, mother=e_mdie))}, A=(45, 1100, 1.2), D=(40, 1400, 1.1), E=(240, 4400, 1.4), C=(425, 3000, 1.6), B=(330, 9000, 1.7)),
"cover": fam({
    "A": _("Wet hide", "Heavy wet hide is drawn over the ground; the cover opens fold by fold and its air flutters out through a wet slit.", "sacks, cloth, sludge, water, breath", dict(crawl=a_crawl, breath=a_br)),
    "B": _("Growing frost", "Tiny brittle ticks as of frost that grows; the breath is two soft chords on wine glasses.", "splinters of glass, rubbed glass", dict(crawl=b_crawl, breath=b_br)),
    "C": _("Small rain of legs", "A dry patter of countless small legs; the breath is a low field of crickets that swells and fades.", "wood taps, a slow rasp", dict(crawl=c_crawl, breath=c_br)),
    "D": _("Sleeping weight", "Something enormous shifts deep below; then it breathes in through its nose and out with a low voice.", "chimney wind, gliding animal voice, breath, cave", dict(crawl=d_crawl, breath=d_br)),
    "E": _("Iron lung", "Scrap and cable are dragged along while a far radio mutters; a machine breathes through a gas mask.", "steel scrapes, radio chatter, gas mask, motor hum", dict(crawl=e_crawl, breath=e_br))}, A=(50, 1100, 1.2), C=(350, 3200, 1.4), E=(220, 3000, 1.3), B=(180, 6000, 1.4), A_breath=(150, 2400, 1.3))}
