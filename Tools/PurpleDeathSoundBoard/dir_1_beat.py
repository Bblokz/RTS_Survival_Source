from dir_1_base import *
B3 = [i * NB / 3 for i in range(3)]; H6 = [i * HB / 6 for i in range(6)]
SH = [0., 2.4, 4.8, 7.2]

# ================================================================ heartbeat
def each(s, when, make, *more):
    """The same moment on every beat, never twice the same take."""
    b = buf(s)
    for i, at in enumerate(when):
        for x, d, db in make(i): put(b, x, at + d + .003, db, True)
    return b
# ---- A: a pump full of water. Hide closes, water is pushed through a pipe and runs back while the nest breathes
def a_beat(rng):
    b = each(NB, B3, lambda i: ((bp(meat(rng, -13, .5), 60, 900), 0, -4), (bp(water(rng, -7, 1.2), 60, 2600), .01, 0), (bell_curve(bp(slurp(rng, 1.4, -4, -13), 80, 2000), .35), .3, -8)))
    run = bp(loop(sludge(rng, NB + 1.5, 3), NB), 60, 1600) * swell(NB, NB / 3, (0, .5), (.8, 1), (1.8, .6), (2.857, .5)); put(b, run, 0, -6, True); return b
def a_mother(rng):
    def beat(i):
        if i % 2 == 0: return (bp(meat(rng, -17, .8), 50, 700), 0, -3), (bp(water(rng, -11, 1.6), 60, 2000), .01, 0), (bell_curve(bp(slurp(rng, 1.4, -8, -17), 70, 1500), .4), .3, -8)
        return (bp(meat(rng, -15, .6), 60, 800), 0, -6), (glug(rng, 70, .35), .16, -12)
    b = each(HB, H6, beat); run = bp(loop(sludge(rng, HB + 1.5, 0), HB), 60, 1300) * swell(HB, HB / 3, (0, .5), (1., 1), (2.4, .6), (3.571, .5)); put(b, run, 0, -6, True); return b
# ---- B: a finger pushes a great glass bowl: soft knock, the bowl hums and dies
def felt(rng, f, s, d): return decay(ring_modes(f, s, rng, d, THICK, .5), d * 2, .006)
def b_beat(rng):
    b = each(NB, B3, lambda i: ((felt(rng, 174, 2.4, .5), 0, 0), (bp(R(rng, "bullet_impact_body_thump_*", -4, .3), 70, 500), 0, -4), (bell_curve(bowed(349, 1.9, rng, (1, 1.58, 2.32), .3), .4, 1.4), .15, -14)))
    put(b, bp(loop(bowed(174, NB + 1.5, rng, (1, 1.58, 2.32), .4), NB), 60, 900) * swell(NB, NB / 3, (0, .6), (.7, 1), (2.857, .6)), 0, -9, True); return b
def b_mother(rng):
    b = each(HB, H6, lambda i: ((felt(rng, (131, 175)[i % 2], 3., (.8, .45)[i % 2]), 0, (0, -5)[i % 2]), (bp(R(rng, "bullet_impact_body_thump_*", -8, .4), 60, 450), 0, (-3, -9)[i % 2])))
    for i in range(3): put(b, bell_curve(bowed(262 * (1, .944, 1)[i], 3.2, rng, (1, 1.58, 2.32), .5), .4), H6[2 * i] + .2, -13, True)
    put(b, bp(loop(bowed(131, HB + 1.5, rng, (1, 1.58, 2.32, 3.41), .5), HB), 60, 900), 0, -9, True); return b
# ---- C: all legs inside stamp at once, then the wave runs out over the shell
def stamp(rng, s, n, spread, body): return clicks(rng, np.abs(rng.normal(0, spread, n)), s, body, .4)
def dull(rng): return bp(bigleg(rng), 150, 1900)
def roll(rng, s, n=34): t = s * np.linspace(0, 1, n) ** 1.5; return clicks(rng, t, s, dull, .1) * np.linspace(1, .12, len(tt(s)))
def c_beat(rng):
    b = each(NB, B3, lambda i: ((bp(shell(rng, 128, .4), 70, 1200), 0, -1), (stamp(rng, 1., 34, .12, dull), 0, -4), (roll(rng, 1.7), .12, -5)))
    put(b, scatter(rng, NB, times(rng, NB, 9), dull, -10, 0, True), 0, -24, True); put(b, bp(loop(stridulate(rng, NB + 1.5, 23, (380, 700), 7), NB), 200, 1300) * swell(NB, NB / 3, (0, .4), (.8, 1), (1.7, .4), (2.857, .4)), 0, -20, True); return b
def c_mother(rng):
    b = each(HB, H6, lambda i: ((bp(shell(rng, (82, 118)[i % 2], .6), 60, 1000), 0, (0, -5)[i % 2]), (stamp(rng, 1.2, (60, 26)[i % 2], (.16, .07)[i % 2], dull), 0, (-3, -8)[i % 2]), (roll(rng, 1.3, (44, 20)[i % 2]), .1, (-5, -9)[i % 2])))
    put(b, bp(loop(stridulate(rng, HB + 1.5, 15, (260, 520, 900), 7), HB), 150, 1300) * swell(HB, HB / 3, (0, .4), (1., 1), (2.2, .4), (3.571, .4)), 0, -18, True); put(b, scatter(rng, HB, times(rng, HB, 9), dull, -10, 0, True), 0, -25, True); return b
# ---- D: no muscle at all: something asleep pushes water away with every breath
def d_beat(rng):
    b = each(NB, B3, lambda i: ((decay(bp(boom(rng, 58, 1.2, .16), 40, 600), .4, .012), 0, -9), (sh(moan(rng, 1.9, ((0, 98), (.5, 147), (1.9, 82)), .6, .15), (0, 0), (.04, .8), (.4, 1), (1.9, 0)), 0, -3), (sh(lung(rng, 1.7, ((0, 300), (.5, 520), (1.7, 220))), (0, 0), (.5, 1), (1.7, 0)), .1, -15)))
    return space(b, rng, .8, .35, 60, 1500, True)
def d_mother(rng):
    def beat(i):
        if i % 2 == 0: return (decay(bp(boom(rng, 44, 1.6, .25), 36, 500), .6, .012), 0, -7), (sh(moan(rng, 1.75, ((0, 73), (.6, 110), (1.75, 87)), .66, .2, 12), (0, 0), (.04, .8), (.6, 1), (1.75, .15)), 0, 0)
        return (decay(bp(boom(rng, 60, 1., .12), 36, 500), .4, .012), 0, -7), (sh(moan(rng, 1.8, ((0, 87), (1.8, 58)), .66, .2, 12), (0, .2), (.05, .8), (1.8, 0)), 0, -7), (sh(lung(rng, 1.7, ((0, 480), (1.7, 170)), (150, 330, 700)), (0, 0), (.3, 1), (1.7, 0)), 0, -13)
    return space(each(HB, H6, beat), rng, 1.3, .45, 60, 1200, True)
# ---- E: an engine that is turned over on every beat and never catches
def cough(rng, s, semi, strokes):
    """A few strokes of a heavy engine, slower and slower."""
    t = np.cumsum(np.geomspace(.062, .15, strokes)) - .062; x = buf(s); src = k.raw("S_KingTiger_Idle")
    for i, a in enumerate(t):
        j = int(rng.uniform(1, 18) * SR); g = k.pitched(src[j: j + 9000], semi); g = on(g, .7); pd.add(x, decay(g, .05) * .85 ** i, a, False)
    x = pd.unit(x); return crush(pd.unit(x + 1.2 * sum(pd.unit(resonate(x, f, 12)) for f in (233, 370, 590)) / 1.5), 1.6)
def sag(rng, s, p, semi):
    """The motor hum strains: every beat pulls its speed down, then it climbs back."""
    pts = sorted({(round(i * p + d, 4), semi + v) for i in range(5) for d, v in ((0, 0), (.25, -5), (p - .02, 0)) if i * p + d <= s + 1.6}); return bp(loop(tape(k.raw("background_hum_engine_motor_ambience_02"), s + 1.5, *pts), s), 150, 2000)
def crank(rng, b, when, gap, n, semi, db, mid=False):
    """Between two beats the starter goes on turning it, slower and softer."""
    g = [cough(rng, .3, semi, 1) for _ in range(6)]
    for a in when:
        for i in range(3, n):
            if not .42 < i / n < .72 or not mid: put(b, g[rng.integers(6)], a + gap * i / n, db - 1.2 * i, True)
def e_beat(rng):
    b = each(NB, B3, lambda i: ((cough(rng, 1., -3, 6), 0, 0), (bp(R(rng, "metal_drum_impact_thud_*", -9, .5), 60, 700), 0, -9), (bell_curve(bp(R(rng, "hydraulic_strut_air_gas_shock_door_*", -14, 1.4), 200, 1800), .3), .55, -15)))
    crank(rng, b, B3, NB / 3, 13, 2, -4)
    put(b, sag(rng, NB, NB / 3, 1), 0, -8, True); return b
def e_mother(rng):
    def beat(i):
        if i % 2 == 0: return (cough(rng, 1.4, -8, 8), 0, 0), (bp(church(rng, 220, 3., .9), 60, 1200), 0, 0), (bp(R(rng, "metal_drum_impact_thud_*", -14, .7), 50, 600), 0, -4)
        return (bp(church(rng, 185, 2.4, .7), 60, 1400), 0, -2), (bp(R(rng, "metal_drum_impact_thud_*", -10, .5), 50, 900), 0, -5), (bell_curve(bp(R(rng, "hydraulic_strut_air_gas_shock_door_*", -17, 1.5), 150, 1400), .3), .3, -15)
    b = each(HB, H6, beat); crank(rng, b, H6[::2], HB / 3, 15, -2, -9, True); put(b, sag(rng, HB, HB / 3, -3), 0, -7, True); return b

# ================================================================ warning and burst
def cells(rng, rate, make, db0=-22, db1=-6, s=9.6):
    """Events that get denser and louder towards every shock and drop back behind it; the loop never starts anew."""
    return scatter(rng, s, times(rng, s, lambda t: rate * (.15 + ((t % 2.4) / 2.4) ** 1.7)), make, -8, 0, True, 14, lambda t: db0 + (db1 - db0) * (t % 2.4) / 2.4)
def rise(x, s=2.4): q = np.linspace(0, 1, len(x)); return x * (.08 + .92 * q ** 1.8) * np.clip((1 - q) / .025, 0, 1)
# ---- A: the ground boils over
def a_warn(rng):
    b = each(9.6, SH, lambda i: ((meat(rng, -15, .8), 0, 0), (water(rng, -12, 1.4), .01, -2), (rise(slurp(rng, 2.4, -17, -3)), 0, -8), (rise(rope(rng, 2.4, -16, -4)), 0, -10)))
    put(b, cells(rng, 13, lambda r: glug(r, r.uniform(90, 210), r.uniform(.1, .24))), 0, -9, True); return b
def gushes(x, p, first=.5):
    """The mass comes out in heaves, as from a cut throat."""
    t = tt(len(x) / SR)[: len(x)]; t = np.pad(t, (0, len(x) - len(t)), mode="edge"); q = np.maximum(t - first, 0) % p; return x * np.where(t < first, 1, .06 + .94 * np.minimum(q / .04, 1) * np.exp(-q / (.32 * p)))
def a_burst(rng):   # the sack rips, its water comes out in one mass, pours and drips away
    s = 4.2; return gushes(lay(s, (meat(rng, -9, .8), 0, 0), (rags(rng, .7, -2), .02, -5), (water(rng, -9, 1.8), .06, 0), (water(rng, -5, 1.4), .45, -2), (water(rng, -3, 1.4), .95, -4), (water(rng, -2, 1.2), 1.5, -7), (sh(slurp(rng, 2.4, -2, -13), (0, 1), (2.4, .1)), 1.2, -5), (scatter(rng, s, 1.2 + 2.8 * rng.beta(1, 1.6, 26), lambda r: R(r, "water_drop_drip_single_*", r.uniform(-14, -6)), -14, 0), 0, -14)), .46, .45)
def a_mburst(rng):  # three layers rip one after the other, a wave rolls out and drains back
    s = 7.; b = lay(s, (meat(rng, -15, 1.2), 0, 0), (rags(rng, 1.2, -5), .02, -5), (water(rng, -13, 2.6), .05, 0), (rags(rng, 1., -6), .62, -5), (meat(rng, -12, .9), .62, -4), (water(rng, -10, 2.), .66, -3), (rags(rng, 1.2, -10), 1.35, -7), (water(rng, -12, 2.2), 1.4, -4), (sh(slurp(rng, 4., -9, -21), (0, .2), (.8, 1), (4., .1)), 1.8, -8))
    put(b, scatter(rng, s, 2.4 + 4.3 * rng.beta(1, 1.5, 40), lambda r: glug(r, r.uniform(80, 220), r.uniform(.1, .25)) if r.random() < .5 else R(r, "water_drop_drip_single_*", r.uniform(-16, -8)), -14, 0), 0, -12); return gushes(b, .62, .6)
# ---- B: the floor is glass and it is cracking
def b_warn(rng):
    b = each(9.6, SH, lambda i: ((glass(rng, 196, 2., .5), 0, 0), (ice(rng, -4, .4), 0, -11), (rise(bowed(glis(185, 330, 2.4), 2.4, rng, (1, 1.58, 2.32, 3.41), .4)), 0, 0)))
    put(b, cells(rng, 10, crackle_glass, -20, -3), 0, -13, True); return b
def b_burst(rng):   # the dome goes at once, shards rain, some still slide
    s = 4.2; return lay(s, (smash(rng, 2.4, 50, 900, 4600, -3, 155), 0, 0), (glass(rng, 466, 2.6, .9), 0, -1), (smash(rng, 1.4, 30, 900, 4800, 0, 262), .42, -4), (shards(rng, 3.4, 50, 1100, 4800, 2.2, .06), .3, -8), (scatter(rng, s, 1.5 + 2.4 * np.sort(rng.beta(1, 2, 22)), lambda r: glass(r, r.uniform(500, 1500), .4, .07), -14, 0), 0, -13), (sh(bowed(glis(415, 311, 3.4), 3.4, rng, THICK[:4], .2), (0, 1), (3.4, 0)), .1, 0))
def b_mburst(rng):  # a cathedral of glass: it breaks, hangs for a moment, and the upper part follows
    s = 7.; return space(lay(s, (smash(rng, 3., 50, 700, 3600, -7, 117), 0, 0), (boom(rng, 58, 1.6, .25), 0, -7), (glass(rng, 262, 3.5, 1.3), 0, 0), (scatter(rng, s, .4 + .7 * np.linspace(0, 1, 26) ** .6, crackle_glass, -8, 0), 0, -9), (smash(rng, 3., 80, 700, 4200, -5, 131), 1.15, 0), (boom(rng, 66, 1.2, .2), 1.15, -8), (smash(rng, 2., 40, 900, 4600, -2, 208), 1.9, -5), (shards(rng, 4.6, 70, 900, 4400, 2, .07), 1.3, -9), (sh(bowed(glis(294, 196, 5.4), 5.4, rng, THICK[:5], .2), (0, 0), (.4, 1), (5.4, 0)), 1.3, 0)), rng, .7, .2)
# ---- C: a rattlesnake as large as a house
def c_warn(rng):
    b = each(9.6, SH, lambda i: ((shell(rng, 92, .6), 0, 0), (stamp(rng, 1., 40, .05, bigleg), 0, -2), (rise(ratchet(rng, 2.4, ((0, 6), (1.2, 13), (2.4, 34)))), 0, 0), (rise(stridulate(rng, 2.4, glis(24, 95, 2.4), (600, 1150, 1900), 8)), 0, -11)))
    put(b, cells(rng, 12, leg, -18, -4), 0, -16, True); return b
def run_out(rng, s, n, late=1.6): return scatter(rng, s, s * rng.beta(1, late, n), lambda r: bigleg(r) if r.random() < .5 else leg(r), -12, 0, gain=lambda t: -14 * t / s)
def c_burst(rng):   # the shell splits, thousands of legs come out and run away
    s = 4.2; w = sh(wings(rng, 3.6, 16, 110, 260), (0, 0), (.25, 1), (1.4, .5), (3.6, 0)); return lay(s, (shell(rng, 120, .6), 0, 0), (cut(on(k.pitched(k.raw("S_Tree_Destruction_2"), -3), .5), .5, .001, .4), 0, -4), (R(rng, "S_KU_Crush_FenceWood_*", -8, .8, .5), 0, -2), (run_out(rng, 4., 170), .12, 0), (w, .2, -9), (R(rng, "S_KU_Crush_Reeds_*", -4, 1.4), .35, -8))
def c_mburst(rng):  # it splits twice; the brood comes in two waves, the second flies
    s = 7.; w = sh(wings(rng, 5., 26, 70, 190), (0, 0), (.6, 1), (2., .7), (5., 0)); return lay(s, (shell(rng, 72, 1.), 0, 0), (cut(on(k.pitched(k.raw("S_Tree_Destruction_3"), -7), .5), .8, .001, .6), 0, -4), (run_out(rng, 3.2, 130), .15, -2), (shell(rng, 98, .8), 1.5, -2), (R(rng, "S_KU_Crush_FenceWood_*", -11, 1.2, .5), 1.5, -2), (run_out(rng, 5.2, 260, 2.), 1.6, 0), (w, 1.7, -6), (ratchet(rng, 2., ((0, 14), (2., 4))), 4.8, -15))
# ---- D: something surfaces under the street
def d_warn(rng):
    b = each(9.6, SH, lambda i: ((boom(rng, 52, 2., .35), 0, 0), (cut(on(k.pitched(k.raw("thunder_lightning_strike_rumble_0%d" % (i + 1)), -4), .5), 2., .002, 1.4), 0, -8), (rise(moan(rng, 2.4, ((0, 48), (1.4, 66), (2.4, 122)), .82, .9, 14)), 0, -4), (rise(lung(rng, 2.4, ((0, 220), (2.4, 900)))), 0, -13)))
    return space(b, rng, .8, .25, 60, 1500, True)
def d_burst(rng):   # it breaks the surface, blows out its air, and roars once
    s = 4.2; return space(lay(s, (boom(rng, 74, 1.6, .28), 0, 0), (cut(on(k.pitched(k.raw("thunder_lightning_strike_rumble_02"), 1), .5), 1.8, .002, 1.2), 0, -4), (sh(lung(rng, 2.2, ((0, 1900), (.5, 1100), (2.2, 300))), (0, 1), (.4, .7), (2.2, 0)), .03, -4), (sh(moan(rng, 2.6, ((0, 92), (.45, 196), (1.1, 168), (2.6, 62)), .8, 1.1, 14), (0, 0), (.25, 1), (1.2, .8), (2.6, 0)), .3, -2)), rng, 1., .3)
def d_mburst(rng):  # twice as large: blow, a long roar that breaks, a second lower one, the street answers
    s = 7.; b = lay(s, (boom(rng, 46, 2.6, .5), 0, 0), (cut(on(k.pitched(k.raw("thunder_lightning_strike_rumble_03"), -5), .5), 4., .002, 3.), 0, -4), (sh(lung(rng, 3., ((0, 1500), (.6, 800), (3., 200)), (150, 330, 700)), (0, 1), (.6, .7), (3., 0)), .04, -5), (sh(moan(rng, 3., ((0, 60), (.7, 139), (1.3, 124), (1.5, 160), (3., 52)), .84, 1.3, 16), (0, 0), (.4, 1), (1.8, .8), (3., 0)), .45, -1), (sh(moan(rng, 2.4, ((0, 52), (.6, 78), (2.4, 36)), .84, 1.1, 16), (0, 0), (.4, 1), (2.4, 0)), 3.5, -5)); return space(b, rng, 1.7, .45)
# ---- E: it winds a siren it found, under the street, among steel
def cook(rng, s):
    """Swallowed ammunition goes off inside it."""
    return cut(k.pitched(k.raw("S_AmmoCookOff_MGGurt_Burst"), -4), s, .001, .5)
def e_warn(rng):
    b = each(9.6, SH, lambda i: ((steel(rng, -5, 1.6), 0, -4), (church(rng, 262, 1.6, .4), 0, 3), (rise(space(siren(rng, 2.4, (0, 130), (1.2, 260), (2.4, 520)), rng, .3, .4)), 0, 0), (rise(hull(rng, 2.4, -3, 4)), 0, -16)))
    put(b, bp(loop(motor(rng, 11.2, (0, -5)), 9.6), 60, 1500) * swell(9.6, 2.4, (0, .3), (2.35, 1), (2.4, .3)), 0, -12, True); return b
def e_burst(rng):   # a boiler goes; a train horn sticks and chokes; plates come down
    s = 4.2; h = crush(tape(on(k.raw("train_horn_01"), .5)[: int(.75 * SR)], 2.4, (0, -4), (1.1, -5), (2.4, -16)), 1.5); return space(lay(s, (steel(rng, -8, 1.4), 0, 0), (R(rng, "S_AmmoCookOff_MGGurt_Burst", -9, .5), 0, -9), (boom(rng, 84, .8, .14), 0, -1), (R(rng, "MetalDebrisCollapse_*", -5, 2.6, .4), .03, -8), (sh(h, (0, 0), (.1, 1), (1.3, .7), (2.4, 0)), .2, 0), (cook(rng, 1.7), 1.15, -2), (sh(hiss(rng, 2.4, ((0, 2600), (2.4, 900)), .4), (0, 1), (2.4, 0)), .05, -11), (R(rng, "MetalDebrisCollapse_[34]", -8, 2.2, .3), 1.5, -9)), rng, .3, .2)
def e_mburst(rng):  # tower: explosion, the siren runs down for six seconds, a bell falls and rolls
    s = 7.; b = lay(s, (steel(rng, -14, 2.), 0, 0), (boom(rng, 62, 1.4, .26), 0, 0), (R(rng, "HeavyMetalObj_Collapse_*", -7, 3.2, .4), .02, -6), (sh(siren(rng, 6., (0, 470), (.8, 440), (6., 70)), (0, 0), (.2, 1), (3.5, .7), (6., 0)), .3, -1), (cook(rng, 1.8), 2.9, -4), (cook(rng, 1.4), 4.9, -9), (church(rng, 138, 3.5, 1.1), 1.35, -2), (church(rng, 131, 2.5, .8), 2.0, -6), (church(rng, 138, 2., .6), 2.42, -10), (R(rng, "MetalDebrisCollapse_5", -8, 4., .3), 1.4, -5), (cut(hull(rng, 2.6, -2, -9), 2.6, .3, 1.), 3.8, -8)); return space(b, rng, .6, .25)

# ================================================================ surge and weak spot
def a_surge(rng):   # everything sucks back, then a wall of water and hide runs over the ground
    s = 4.6; t = 1. + 2.9 * np.sort(rng.beta(1, 1.7, 34)); return gushes(lay(s, (cut(slurp(rng, 1.15, -18, -3) * np.linspace(.1, 1, len(tt(1.15))) ** 1.5, 1.15, .1, .03), 0, -5), (cut(bag(rng, 1.1, -14, -5) * np.linspace(.1, 1, len(tt(1.1))), 1.1, .1, .03), 0, -8), (water(rng, -11, 2.), 1.02, 0), (meat(rng, -12, .7), 1.02, -3), (scatter(rng, s, t, lambda r: water(r, r.uniform(-10, -3), .9), -8, 0, gain=lambda u: -5 * (u - 1)), 0, -1), (sh(slurp(rng, 3., -4, -16), (0, 1), (3., 0)), 1.2, -8)), .5, 1.45)
def a_weak(rng):    # an artery: pop, a jet that pumps five times and runs dry
    s = 2.4; t = tt(2.3); p = np.zeros(len(t))
    for i, a in enumerate((0, .27, .57, .92, 1.36)): p += (t >= a) * np.exp(-np.maximum(t - a, 0) / .1) * .74 ** i * np.minimum(1, np.maximum(t - a, 0) / .012)
    jet = (hiss(rng, 2.3, ((0, 2400), (2.3, 1100)), .5) + .8 * tape(bp(k.raw("footstep_water_splash_heavy_wading_08"), 300, 4000), 2.3, (0, 3), (2.3, -6))) * p
    return lay(s, (meat(rng, -2, .5), 0, 0), (R(rng, "S_Cactus_Destroyed*", -3, .6, .5), 0, -3), (jet, .02, -1), (water(rng, -4, 1.2), .3, -8), (scatter(rng, s, .5 + 1.7 * rng.beta(1, 1.4, 22), lambda r: R(r, "water_drop_drip_single_*", r.uniform(-10, -2)), -12, 0), 0, -9))
def b_surge(rng):   # glass sings up, then the crack front runs outwards like ice on a lake
    s = 4.6; f = lambda r: crackle_glass(r); t = 1. + 3.3 * np.sort(rng.beta(1, 2.2, 90)); 
    b = lay(s, (sh(bowed(glis(140, 349, 1.15), 1.15, rng, THICK[:5], .7), (0, 0), (1.05, 1), (1.15, 0)), 0, -3), (R(rng, "footstep_ice_crack_spilt_01_long", -5, 3.4, .5), 1.02, -9), (glass(rng, 262, 2.6, .8), 1.02, 0), (sh(bowed(glis(698, 233, 3.4), 3.4, rng, THICK[:4], .3), (0, 0), (.05, 1), (1., .6), (3.4, 0)), 1.05, -3), (scatter(rng, s, t, f, -12, 0, gain=lambda u: -4 * (u - 1)), 0, -9), (shards(rng, 2.6, 70, 1000, 4200, 1.8), 1.1, -10))
    for a, d in ((1.04, 2), (1.36, 0), (1.8, -2), (2.35, -5), (3.05, -9)): put(b, whip(rng, rng.uniform(2400, 3400), rng.uniform(280, 420), .7), a, d - 5)
    return space(b, rng, .5, .25)
def b_weak(rng):    # one vessel bursts, bright and clean, and its rim rings on
    s = 2.4; return lay(s, (smash(rng, 1.6, 40, 1400, 5600, 0, 233), 0, -2), (glass(rng, 466, 2.2, .9), 0, 0), (glass(rng, 587, 2., .5), .03, -9), (shards(rng, 2., 30, 1500, 5600, 2.2, .12), .12, -9), (scatter(rng, s, .8 + np.array((0, .22, .4, .55, .67, .77, .85)), lambda r: glass(r, 740, .4, .06), -3, 0, pool=3, gain=lambda u: -9 * (u - .8)), 0, -12))
def c_surge(rng):   # a locust cloud takes off under your feet and the walkers run after it
    s = 4.6; n = int(round(s * SR)); w = tape(wings(rng, 4., 26, 80, 190), s, (0, -9), (1., 2), (1.6, 0), (4.6, -11)) ; return lay(s, (sh(w, (0, 0), (.95, .8), (1.1, 1), (2.2, .5), (4.6, 0)), 0, -7), (sh(ratchet(rng, 1.05, ((0, 8), (1.05, 60))), (0, .1), (1., 1), (1.05, 0)), 0, -5), (R(rng, "S_KU_Crush_Reeds_*", -6, 1.4), 1., -8), (run_out(rng, 3.5, 170, 2.), 1.02, 0))
def c_weak(rng):    # a nut is cracked and its hard seeds bounce away
    s = 2.4; b = lay(s, (shell(rng, 330, .3), 0, 0), (R(rng, "S_KU_Crush_FenceWood_*", -1, .6, .5), 0, 0), (R(rng, "bone_break_neck_snap_crack_*", -2, .3, .4), .0, -3), (scatter(rng, s, .05 + .8 * rng.beta(1, 2, 16), leg, -12, 0), 0, -9))
    for j in range(7):
        t, g, f = rng.uniform(.08, .5), rng.uniform(.16, .34), rng.uniform(500, 1300)
        while g > .02 and t < 2.3: put(b, chitin(rng, f, f * 1.05, .012), t, -1 - 12 * (t / 2.3)); t += g; g *= .76
    return b
def d_surge(rng):   # one breath in; then the breath out that goes over the city
    s = 4.6; return space(lay(s, (sh(lung(rng, 1.05, ((0, 250), (1.05, 1500))), (0, 0), (.95, 1), (1.05, 0)), 0, -5), (sh(moan(rng, 1.05, ((0, 55), (1.05, 116)), .8, .8, 12), (0, 0), (.95, 1), (1.05, 0)), 0, -8), (boom(rng, 60, 1.6, .3), 1.05, 0), (sh(lung(rng, 3.3, ((0, 1700), (.6, 1000), (3.3, 220))), (0, 0), (.06, 1), (1., .7), (3.3, 0)), 1.05, 0), (sh(moan(rng, 3., ((0, 139), (.5, 185), (3., 58)), .74, .7, 12), (0, 0), (.3, 1), (3., 0)), 1.1, -4)), rng, 1., .3)
def d_weak(rng):    # a vein of pressure: hollow pop, a yelp that drops, a long relieved breath
    s = 2.4; return space(lay(s, (boom(rng, 128, .8, .1), 0, 0), (R(rng, "cinematic_deep_boom_impact_01", 7, 1.), 0, -4), (sh(moan(rng, 1.1, ((0, 520), (.12, 700), (.4, 380), (1.1, 110)), .6, .6), (0, 0), (.02, 1), (.5, .7), (1.1, 0)), .03, -2), (sh(lung(rng, 1.8, ((0, 2100), (1.8, 320))), (0, 1), (.2, .6), (1.8, 0)), .03, -5)), rng, .7, .3)
def e_surge(rng):   # a locomotive starts, slips, and passes with its horn
    s = 4.6; t, g = 0., .3; b = buf(s)
    while t < 4.2:
        c = sh(hiss(rng, .26, ((0, 1500), (.26, 420)), .7), (0, 0), (.012, 1), (.26, 0)); put(b, c, t, -13 + (5 * min(t, 1.1) if t < 1.1 else 5.5 - 5 * (t - 1.1))); put(b, R(rng, "metal_drum_impact_thud_*", -8, .25), t, -14 + (6 * min(t, 1.1) if t < 1.1 else 6 - 5 * (t - 1.1))); t += g; g = max(g * .82, .085)
    h = tape(on(k.raw("train_horn_01"), .5)[: int(.75 * SR)], 2.2, (0, 0), (.4, 0), (.9, -5), (2.2, -7)); put(b, sh(h, (0, 0), (.15, 1), (.6, .8), (2.2, .0)), .98, 3); put(b, sh(hull(rng, 3.4, 2, -6, "metal_scrape_deep_grind_squeak_0[567]"), (0, 1), (3.4, 0)), 1.05, -6); put(b, steel(rng, -9, 1.2), 1.02, -3); return space(b, rng, .4, .2)
def e_weak(rng):    # a steam pipe: bang, the whistle falls, bolts come down on steel
    s = 2.4; w = hiss(rng, 2., ((0, 2600), (.3, 1800), (2., 420)), .2); w = pd.unit(w * (1 + .5 * smooth(rng, len(w), 15, 60))) + .5 * pd.unit(tape(on(k.pick(rng, "hydraulic_strut_air_gas_shock_door_*")), 2., (0, 0), (2., -16))); b = lay(s, (steel(rng, -3, .9), 0, -3), (R(rng, "bullet_impact_metal_heavy_*", -5, .8), 0, -1), (sh(w, (0, 1), (.6, .6), (2., 0)), .02, -2))
    for i in range(5):
        t, g, f = .35 + .17 * i, .2, rng.uniform(620, 1500)
        while g > .025 and t < 2.3: put(b, ping(rng, f, .2, .05), t, -8 - 7 * t); t += g; g *= .68
    return b

_ = lambda *a: dict(zip(("name", "line", "made", "slots"), a))
D = {"nest_beat": fam({
    "A": _("Flooded pump", "Hide closes with a dull slap, pushes water through a pipe, and the water runs back.", "flesh hits, sacks and wading water played low, sludge", dict(nest=a_beat, mother=a_mother)),
    "B": _("Humming bowl", "A soft knock on a great glass bowl; it hums and fades until the next one.", "softly struck and rubbed glass", dict(nest=b_beat, mother=b_mother)),
    "C": _("All legs stamp", "Everything that lives inside taps the shell at the same moment and the wave runs out.", "hollow wood knocks, dull leg taps, a slow rasp", dict(nest=c_beat, mother=c_mother)),
    "D": _("Sleeping giant", "A low voice swells and sinks with every breath, with pressure under it and a cave around it.", "gliding animal voice, pressure, breath, cave", dict(nest=d_beat, mother=d_mother)),
    "E": _("Engine that never starts", "An engine is turned over at every beat, its hum sags and climbs back, and it never catches; in the mother a bell beats with it.", "King Tiger engine, motor hum, door hydraulics, a bell", dict(nest=e_beat, mother=e_mother))}, C=(480, 4600, 1.6), E=(350, 3300, 1.5), B=(240, 6000, 1.6), A=(55, 900, 1.2)),
"nest_warning": fam({
    "A": _("Boiling over", "Big bubbles and tight sinew push up to each shock; then a sack rips and its water comes out in heaves.", "wading water, bubbles, bow strings, reeds and flesh hits", dict(warning=a_warn, burst=a_burst, mother_burst=a_mburst)),
    "B": _("Glass floor", "The floor cracks and its note climbs to each shock; then it all shatters and rains down.", "cracking ice, struck and rubbed glass, shards", dict(warning=b_warn, burst=b_burst, mother_burst=b_mburst)),
    "C": _("Giant rattlesnake", "A dry rattle speeds up to each shock; then the shell splits and thousands of legs run out.", "breaking wood and trees, leg taps, a rasp, wings", dict(warning=c_warn, burst=c_burst, mother_burst=c_mburst)),
    "D": _("It surfaces", "A growl climbs under the street to each boom; then something breaks through, blows out its air and roars.", "pressure booms, thunder, gliding animal voice, breath", dict(warning=d_warn, burst=d_burst, mother_burst=d_mburst)),
    "E": _("Siren underground", "Steel is struck and an air raid siren is wound up from below; then a boiler bursts, a train horn chokes and swallowed ammunition goes off; in the mother the siren runs down and a bell falls.", "drums and plates, a hand siren, train horn, cartridges, bell", dict(warning=e_warn, burst=e_burst, mother_burst=e_mburst))}, A_burst=(45, 850, 1.2), A_mother_burst=(45, 1000, 1.2), E_burst=(260, 3000, 1.5), E_mother_burst=(230, 2600, 1.5)),
"surge": fam({
    "A": _("Wall of water", "Everything is sucked back, then a wet mass runs outwards in heavy waves; the weak spot pumps out its fluid in five spurts.", "splashes, wading, sacks, flesh hits, drips", dict(surge=a_surge, weakspot=a_weak)),
    "B": _("Ice breaks", "Glass sings up and a crack front runs outwards; the weak spot is one clean vessel that bursts.", "ice cracks, rubbed and struck glass, shards", dict(surge=b_surge, weakspot=b_weak)),
    "C": _("Locusts rise", "A cloud of wings lifts off and legs run after it; the weak spot is a nut that cracks and spills hard seeds.", "wing buzz, reeds, leg taps, breaking wood and bone", dict(surge=c_surge, weakspot=c_weak)),
    "D": _("One great breath", "It breathes in for a second and then out over the whole city; the weak spot pops hollow and yelps.", "breath, pressure booms, gliding animal voice", dict(surge=d_surge, weakspot=d_weak)),
    "E": _("Runaway train", "A steam engine slips, races and passes with its horn; the weak spot is a steam pipe that bangs, and its whistle falls.", "steam puffs, train horn, steel scrapes, bolts on steel", dict(surge=e_surge, weakspot=e_weak))}, A_surge=(45, 1000, 1.2), C_surge=(650, 4500, 1.7))}
