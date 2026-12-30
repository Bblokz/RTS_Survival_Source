from dir_1_base import *

# ---- A: a side of meat
def a_sh(rng):      # flat slap on a wet hide, swallowed at once
    return lay(.62, (bp(meat(rng, -9, .3), 70, 900), 0, 0), (bp(R(rng, "bullet_impact_body_thump_*", -7, .3), 80, 700), 0, -1), (bp(bag(rng, .4, -9, -13), 120, 1100), .05, -11))
def a_wo(rng):      # opens; a gush in three spurts; skin tears
    s = 1.25; gush = bp(hiss(rng, s, ((0, 1900), (.5, 800), (s, 450))) , 200, 3500) * swell(s, .2, (0, 0), (.02, 1), (.09, .1), (.2, 0)) * np.exp(-tt(s) / .5)
    return lay(s, (meat(rng, -1, .5), 0, 0), (rags(rng, .16, 0), .01, -5), (gush, .06, 0))
def a_cl(rng):      # body blow, then sinews pull tight and hold, a squeezed gulp at the end
    return lay(1.75, (meat(rng, -10, .6), 0, 0), (water(rng, -14, .8), 0, -5), (bell_curve(rope(rng, 1.25, -17, -5), .75, .8), .2, -5), (bell_curve(bag(rng, 1.1, -12, -8), .5), .25, -9), (glug(rng, 120, .25), 1.42, -8))
def a_dp(rng):      # two blows, sinews that slip twice, fluid leaves the throat
    return lay(2.45, (meat(rng, -14, .7), 0, 0), (water(rng, -17, 1.), 0, -4), (meat(rng, -12, .6), .24, -4), (bell_curve(rope(rng, .8, -20, -11), .85, .8), .35, -5), (bell_curve(rope(rng, .8, -18, -8), .85, .8), 1.05, -6), (slurp(rng, 1., -8, -19), 1.4, -6), (glug(rng, 88, .3), 1.85, -7), (glug(rng, 75, .3), 2.1, -10))

# ---- B: a black goblet
def b_sh(rng):      # a held glass: tok, no ring
    return lay(.62, (glass(rng, 330, .4, .035), 0, 0), (glass(rng, 415, .3, .022), .012, -5), (bp(R(rng, "bullet_impact_rock_*", -6, .12), 100, 1500), 0, -3), (decay(bowed(330, .5, rng), .12), .03, -17))
def b_wo(rng):      # rings free, a crack runs through it and splinters fall
    s = 1.25; return lay(s, (glass(rng, 262, s, .5), 0, 0), (R(rng, "footstep_ice_crack_spilt_01_short", -2, .8, .5), .02, -11), (scatter(rng, s, .03 +   .45 * np.sort(rng.uniform(0, 1, 12)) ** 1.6, crackle_glass, -10, 0), 0, -7), (shards(rng, .8, 20, 1800, 4800, 1.5), .35, -13))
def b_cl(rng):      # one heavy stroke, then the bowl is squeezed: the note climbs and cracks run faster
    s = 1.75; t = .3 + 1.25 * np.linspace(0, 1, 13) ** .6
    return lay(s, (glass(rng, 220, s, .55), 0, 0), (ice(rng, -2, .2), 0, -9), (sh(bowed(glis(196, 294, 1.4), 1.4, rng, (1, 2.32, 4.25), .5), (0, 0), (.9, 1), (1.3, .8), (1.4, 0)), .25, -6), (scatter(rng, s, t, crackle_glass, -12, 0), 0, -8))
def b_dp(rng):      # lower, already cracked: it buzzes; a piece breaks off at 1.5 s
    s = 2.45; g = glass(rng, 147, s, .8, tilt=.85); g *= 1 + .8 * np.sign(osc(np.full(len(g), 31.)))
    return lay(s, (bp(g, 60, 3000), 0, 0), (ice(rng, -6, .3), 0, -9), (sh(bowed(glis(147, 104, 1.3), 1.3, rng, (1, 2.32, 4.25), .7), (0, 0), (.6, 1), (1.3, 0)), .3, -7), (smash(rng, .9, 30, 900, 3500, -7, 140), 1.5, -4))

# ---- C: a shell full of legs
def c_sh(rng):      # knock on a closed shell; some legs inside answer
    return lay(.62, (shell(rng, 180, .35), 0, 0), (clicks(rng, (.17, .215, .25, .31, .34, .42), .62, leg), 0, -14))
def c_wo(rng):      # the shell splits, something behind it shrieks as a cricket and sinks
    s = 1.25; return lay(s, (shell(rng, 240, .35), 0, 0), (R(rng, "S_KU_Crush_FenceWood_*", -1, .12, .5), .0, -4), (sh(stridulate(rng, .95, glis(150, 46, .95), (900, 1650, 2700), 9), (0, 0), (.05, 1), (.4, .7), (.95, 0)), .06, 0), (legs(rng, s, lambda t: 60 * np.exp(-t / .4)), .1, -9))
def c_cl(rng):      # blow; everybody rattles, faster and faster until it locks
    s = 1.75; return lay(s, (shell(rng, 110, .5), 0, 0), (sh(ratchet(rng, 1.35, ((0, 7), (1, 26), (1.35, 45))), (0, .3), (1.1, 1), (1.3, 1), (1.35, 0)), .25, -4), (clicks(rng, (0,), .2, bigleg), 1.6, -8))
def c_dp(rng):      # deeper blow; the rattle falters in three fits, each slower
    s = 2.45; r = [(sh(ratchet(rng, d, ((0, a), (d, b))), (0, 1), (d * .8, .6), (d, 0)), at, db) for d, a, b, at, db in ((.6, 40, 18, .3, -4), (.6, 28, 9, 1.0, -6), (.65, 16, 5, 1.72, -8))]
    return lay(s, (shell(rng, 74, .7), 0, 0), (sh(stridulate(rng, 1.9, glis(38, 15, 1.9), (420, 800, 1300), 8), (0, 0), (.3, 1), (1.9, 0)), .3, -3), *r)

# ---- D: something large under the hide
def d_sh(rng):      # the blow is lost in depth, a short grunt
    return lay(.62, (bp(boom(rng, 95, .6, .09), 60, 700), 0, 0), (bell_curve(moan(rng, .4, ((0, 98), (.4, 72)), .75, .5), .35), .1, -8))
def d_wo(rng):      # a yelp that breaks upwards and falls, with room behind it
    s = 1.25; y = sh(moan(rng, .85, ((0, 180), (.09, 430), (.3, 330), (.85, 120)), .62, .5), (0, 0), (.02, 1), (.4, .8), (.85, 0)); return space(lay(s, (boom(rng, 110, .7, .1), 0, 0), (y, .02, -2), (sh(hiss(rng, .7, ((0, 900), (.7, 350))), (0, 1), (.7, 0)), .02, -11)), rng, .45, .3)
def d_cl(rng):      # chest blow, held breath, a growl that climbs behind closed teeth
    s = 1.75; g = sh(moan(rng, 1.4, ((0, 62), (1., 88), (1.4, 60)), .82, 1.3, 14), (0, 0), (.35, .8), (1., 1), (1.4, 0)); return space(lay(s, (boom(rng, 62, 1.4, .28), 0, 0), (g, .28, -2), (sh(lung(rng, .5, ((0, 500), (.5, 200))), (0, 1), (.5, 0)), 0, -11)), rng, .5, .25)
def d_dp(rng):      # deeper; two sobs that fall, and the air that goes with them
    s = 2.45; w = lambda d, a, b: sh(moan(rng, d, ((0, a), (.12, a * 1.45), (d, b)), .74, .9, 11), (0, 0), (.08, 1), (d * .6, .7), (d, 0)); return space(lay(s, (boom(rng, 48, 2., .4), 0, 0), (w(.9, 104, 58), .35, -2), (w(1.05, 88, 41), 1.25, -4), (sh(lung(rng, 1., ((0, 700), (1., 220))), (0, 0), (.1, 1), (1., 0)), 1.3, -13)), rng, .7, .35)

# ---- E: what it swallowed answers the shot
def e_sh(rng):      # a shot on a buried plate
    return lay(.62, (ping(rng, 290, .5, .07), 0, 0), (bp(steel(rng, -7, .5), 90, 900), 0, -3), (bp(R(rng, "metal_tin_impacts_soft_*", -6, .3), 150, 1500), 0, -5), (cut(bp(hull(rng, .45, -4, -8), 150, 1200), .45, .05, .2), .12, -14))
def e_wo(rng):      # plate tears, and a man's cry comes out through a pipe
    s = 1.25; c = cry(rng, 1.05, -4); m = talk(c, osc(np.geomspace(150, 105, len(c)), "saw") + .05 * rng.normal(0, 1, len(c)), 20); return space(lay(s, (R(rng, "bullet_impact_metal_heavy_*", -4, .6), 0, -3), (ping(rng, 410, 1., .25), 0, -4), (cut(m, 1.05, .005, .4), .04, 0)), rng, .15, .3, 200, 2500)
def e_cl(rng):      # a boiler is struck and its walls bend; throats inside hold their breath on a note
    s = 1.75; return lay(s, (steel(rng, -9, 1.), 0, -2), (church(rng, 196, 1.7, .5), 0, 0), (bell_curve(hull(rng, 1.4, -1, 6), .6), .2, -3), (sh(men(rng, 1.3, (92, 97, 138), bend=2), (0, 0), (.8, 1), (1.25, .9), (1.3, 0)), .3, -8))
def e_dp(rng):      # a cracked bell deep down, the steel gives, all throats fall together
    s = 2.45; return space(lay(s, (church(rng, 130, 2.4, .9), 0, 0), (steel(rng, -12, 1.2), 0, -4), (cut(hull(rng, 1.4, 3, -5), 1.4, .05, .4), .3, -5), (sh(men(rng, 1.9, (69, 73, 104, 110), ((600, 1000, 2400), (430, 820, 2300), (300, 640, 2100)), -7, .5), (0, 0), (.25, 1), (1.9, 0)), .45, -3)), rng, .4, .2)

D = {"nest_hit": fam({
    "A": dict(name="Side of meat", line="A heavy slap on wet hide; when it hurts it opens and spurts, and the cramps are sinews drawn tight over a gulp.", made="flesh and body hits, water, sacks, bow strings played low", slots=dict(shielded=a_sh, wound=a_wo, clench=a_cl, clench_deep=a_dp)),
    "B": dict(name="Black goblet", line="A thick glass vessel is struck: a dead tok when it is shielded, a ring and a running crack when it hurts, a buzzing broken bowl at the end.", made="struck and rubbed glass, cracking ice", slots=dict(shielded=b_sh, wound=b_wo, clench=b_cl, clench_deep=b_dp)),
    "C": dict(name="Shell full of legs", line="A knock on a hollow shell with something inside; it splits and shrieks as a cricket, and the cramps are rattles that lock or falter.", made="wood knocks, breaking fence wood, leg taps, a rasp", slots=dict(shielded=c_sh, wound=c_wo, clench=c_cl, clench_deep=c_dp)),
    "D": dict(name="Beast under the hide", line="The blow is lost in something huge that grunts, yelps, growls and at last sobs.", made="pressure booms, gliding animal voice, breath", slots=dict(shielded=d_sh, wound=d_wo, clench=d_cl, clench_deep=d_dp)),
    "E": dict(name="Buried boiler", line="Shots ring on swallowed steel; wounds let out a man's cry through a pipe, the cramps bend the walls while throats moan inside.", made="drums, ship steel, a cracked bell, screams and throats", slots=dict(shielded=e_sh, wound=e_wo, clench=e_cl, clench_deep=e_dp))}, D=(40, 1100, 1.1), A_wound=(60, 2600, 1.2))}
