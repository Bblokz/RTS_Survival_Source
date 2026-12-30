from dir_1_base import *

def echo(x, rng, s, dec, share=.8, hi=2200, dark=2600): return far(fit(x, s), rng, dec, .42 * share, hi, dark)
def voice_a(rng, s, pts, wetf):
    """A wet throat as large as a barrel: goat and swan far down, water rattling in it."""
    n = len(tt(s)); src = tape(np.concatenate([on(k.pick(rng, "goat_call_*")), on(k.pick(rng, "goat_call_0[1346]"))]), s, *[(t, 12 * np.log2(f / 420)) for t, f in pts]); f = np.exp(np.interp(tt(s), [p[0] for p in pts], np.log([p[1] for p in pts])))
    g = .12 + .88 * np.clip(np.sin(TAU * np.cumsum(11 + 8 * (f / f.max()) + 1.5 * smooth(rng, n, 1, 5)) / SR), 0, 1) ** .7; src = src * g; b = throat(f, s, rng, ((420, 800, 2100), (620, 1050, 2300), (330, 700, 2000)), .7, .1) * g; return lay(s, (bp(src, 80, 2500), 0, -2), (b, 0, 0), (bp(slurp(rng, s, -10, -14), 150, 1500), 0, wetf))
def ends(x, a=.06, c=.5, hold=.55): s = len(x) / SR; return sh(x, (0, 0), (a, 1), (s * hold, .8), (s, 0))
def a_c1(rng): return echo(lay(3.3, (ends(voice_a(rng, 1.6, ((0, 150), (.35, 247), (.8, 233), (1.6, 131)), -9), .15), 0, 0)), rng, 3.3, .5, .6)
def a_c2(rng): return echo(lay(4.4, (ends(voice_a(rng, 1.9, ((0, 105), (.7, 175), (1.2, 165), (1.9, 98)), -8), .2), 0, 0), (ends(voice_a(rng, .7, ((0, 139), (.7, 92)), -7)), 2.05, -5)), rng, 4.4, .7, .7)
def a_c3(rng): return echo(lay(5.8, (ends(voice_a(rng, 2.9, ((0, 58), (.9, 87), (1.8, 78), (2.9, 46)), -5), .35), 0, 0), (glug(rng, 88, .35), 2.95, -9), (glug(rng, 74, .4), 3.3, -11)), rng, 5.8, 1., .8)
# B: a singing bowl across the city: finger on the rim, the note bends
def rim(rng, s, pts, a=.5): f = np.exp(np.interp(tt(s), [p[0] for p in pts], np.log([p[1] for p in pts]))); return sh(bowed(f, s, rng, (1, 1.58, 2.32, 3.41), .12), (0, 0), (a, 1), (s * .7, .8), (s, 0))
def b_c1(rng): return echo(lay(3.3, (glass(rng, 523, 1., .3, False), 0, -8), (rim(rng, .9, ((0, 523), (.9, 554)), .15), .0, -2), (rim(rng, 1.2, ((0, 698), (.4, 698), (1.2, 622)), .25), .8, 0)), rng, 3.3, .7, .6, 3200, 4000)
def b_c2(rng): return echo(lay(4.4, (rim(rng, 2.6, ((0, 311), (1.1, 466), (1.8, 440), (2.6, 370)), .7), 0, 0), (rim(rng, 1.8, ((0, 466), (1.8, 554)), .8), .8, -7)), rng, 4.4, .9, .7, 3000, 3600)
def b_c3(rng): return echo(lay(5.8, (glass(rng, 131, 3.5, 1.2, False), 0, -4), (rim(rng, 3.6, ((0, 175), (1.3, 196), (3.6, 131)), .9), 0, 0), (rim(rng, 3., ((0, 131), (3., 123)), 1.), .7, -4)), rng, 5.8, 1.3, .8, 2400, 3000)
# C: code knocked on hollow shells, as beetles in timber; the big one drums slowly
def tok(f, d=.05): return lambda rng: lay(.35, (ring_modes(f * rng.uniform(.98, 1.02), .35, rng, d, (1, 1.52, 2.33, 3.4), .6, .01), 0, 0), (bp(R(rng, "bullet_impact_wood_heavy_*", -3, .12), 150, 2000), 0, -6))
def code(rng, s, f, at, d=.05): return sum((lay(s, (tok(f, d)(rng), t, db)) for t, db in at), buf(s))
def c_c1(rng): return echo(code(rng, 3.3, 640, [(.02 + .062 * i, -8 + i) for i in range(8)] + [(.78, 0), (.95, -2)] + [(1.25 + .055 * i, -3 - i) for i in range(6)]), rng, 3.3, .3, .4, 2600, 3600)
def c_c2(rng): return echo(lay(4.4, (code(rng, 4.4, 370, [(t, -9 + 9 * min(t / 1.2, 1)) for t in np.cumsum(np.geomspace(.3, .05, 18)) - .29] + [(2.35, 0), (2.62, -3)], .07), 0, 0), (sh(stridulate(rng, 1.4, glis(40, 95, 1.4), (740, 1200, 1900), 12), (0, 0), (1.1, 1), (1.4, 0)), .7, -7)), rng, 4.4, .4, .45, 2200, 3200)
def c_c3(rng): return echo(lay(5.8, (code(rng, 5.8, 118, [(.02, 0), (.6, -2), (1.18, 0), (1.42, -4), (2.05, 1)], .16), 0, 0), (code(rng, 5.8, 236, [(2.35 + .11 * i * (1 + .04 * i), -7 - i) for i in range(10)], .08), 0, -5), (sh(stridulate(rng, 2.6, glis(26, 12, 2.6), (240, 470, 800), 9), (0, 0), (.8, 1), (2.6, 0)), .5, -8)), rng, 5.8, .7, .5, 1600, 2400)
# D: whales over the roofs
def d_c1(rng): return echo(lay(3.3, (ends(moan(rng, .8, ((0, 330), (.3, 494), (.8, 440)), .5, .1), .1), 0, -2), (ends(moan(rng, 1.1, ((0, 415), (.3, 587), (1.1, 277)), .5, .1), .12), .85, 0)), rng, 3.3, .9, .8)
def d_c2(rng): return echo(ends(moan(rng, 2.7, ((0, 165), (.8, 262), (1.2, 247), (1.7, 330), (2.7, 156)), .55, .15), .4), rng, 4.4, 1.2, .9)
def d_c3(rng): return echo(lay(5.8, (ends(moan(rng, 1.7, ((0, 131), (.6, 185), (1.7, 123)), .5, .05, 8), .3), 0, -1), (ends(moan(rng, 2.3, ((0, 117), (.5, 165), (2.3, 62)), .5, .05, 8), .25), 1.75, 0), (ends(lung(rng, 2.2, ((0, 400), (2.2, 180)))), 2.4, -15)), rng, 5.8, 1.6, .9, 1500)
# E: horns, a dog and a man, bent by something that does not know what they mean
def e_c1(rng): d = on(k.raw("dog_bark_small_03")); return echo(lay(3.3, (tape(d, .42, (0, -5), (.42, -8)), 0, 0), (tape(d, .42, (0, -5), (.42, -8)), .46, -1), (ends(talk(tape(d, 1.1, (0, -14), (1.1, -16)), osc(glis(330, 208, 1.1), "saw"), 18), .05), .95, 1)), rng, 3.3, .5, .6, 2600, 3200)
def e_c2(rng): h = on(k.raw("train_horn_01"), .5)[: int(.7 * SR)]; return echo(lay(4.4, (ends(tape(h, 2.3, (0, -9), (.5, -5), (1.2, -6), (1.3, -3), (2.3, -12)), .15), 0, 0), (ends(men(rng, 1.9, (175, 233), bend=-4), .5), .9, -5)), rng, 4.4, .8, .7, 2600, 3200)
def e_c3(rng): h = on(k.raw("train_horn_02"), .5)[: int(.5 * SR)]; return echo(lay(5.8, (church(rng, 165, 3.6, 1.6), 0, 1), (ends(crush(tape(h, 3.3, (0, -14), (1., -12), (3.3, -19)), 2), .4), .15, -2), (ends(men(rng, 3., (73, 82, 110), bend=-5, rough=.5), .8), .6, -8)), rng, 5.8, 1.2, .8, 1800, 2400)

# ================================================================ cord
P = [i * NB / 3 for i in range(3)]
def pulls(*rows): b = buf(NB); [put(b, x, P[i] + d + .003, db, True) for i in range(3) for x, d, db in rows[0](i)]; return b
def a_loop(rng):    # a wet hawser: it tightens, squeezes out water, slackens
    b = pulls(lambda i: ((bp(meat(rng, -6, .2), 150, 1800), 0, 0), (sh(rope(rng, 1.1, -7, 1), (0, .3), (.03, 1), (.8, .8), (1.1, 0)), 0, 0), (bell_curve(slurp(rng, .9, -2, -10), .4, .8), .5, -6), (sh(rope(rng, .7, -5, -11), (0, 0), (.1, 1), (.7, 0)), 1.35, -9))); put(b, bp(loop(sludge(rng, NB + 1.5, 9), NB), 200, 1800), 0, 0, True); return b
def a_snap(rng):    # whip, splash, the nest groans through water
    s = 3.4; return lay(s, (R(rng, "bow_crossbow_arrow_shoot_type2_*", -6, .4, .5), 0, 0), (meat(rng, -4, .5), 0, 0), (rags(rng, .35, 3), .0, -3), (water(rng, -5, 1.3), .1, -4), (R(rng, "whoosh_weapon_spin_*", -8, .7, .3), .12, -9), (ends(voice_a(rng, 2.2, ((0, 87), (.5, 116), (2.2, 55)), -4), .25), .6, -2), (glug(rng, 90, .3), 2.6, -10), (glug(rng, 78, .3), 2.95, -13))
def b_loop(rng):    # a cable of glass threads: the note climbs under the load and slips back
    b = pulls(lambda i: ((glass(rng, 415, .9, .15), 0, -4), (sh(bowed(np.exp(np.interp(tt(2.), (0, 1., 1.5, 2.), np.log((370, 494, 466, 370)))), 2., rng, (1, 1.58, 2.32, 3.41), .5), (0, .2), (.05, .7), (1., 1), (2., 0)), 0, 0), (clicks(rng, np.sort(rng.uniform(.4, 1.3, 7)), 1.6, crackle_glass), 0, -10))); put(b, loop(bowed(370, NB + 1.5, rng, (1, 1.58), .3), NB), 0, -17, True); return b
def b_snap(rng):    # a glass rod breaks, both ends whip and sing, the nest is a bowl that sinks in pitch
    s = 3.4; z = lambda: whip(rng, 3400, 430, .6); return space(lay(s, (smash(rng, 1., 36, 1400, 5000, 0, 311), 0, 0), (z(), .005, 0), (z(), .17, -5), (z(), .31, -9), (shards(rng, 1.4, 40, 1400, 5000, 2), .08, -7), (sh(bowed(glis(262, 139, 2.6), 2.6, rng, THICK[:5], .7), (0, 0), (.3, 1), (1.4, .8), (2.6, 0)), .6, 0), (scatter(rng, s, .9 + 1.8 * np.sort(rng.beta(1, 1.6, 14)), crackle_glass, -9, 0), 0, -9)), rng, .4, .2)
def c_loop(rng):    # a winch with teeth: it catches tooth by tooth, holds, lets three teeth go
    b = pulls(lambda i: ((ratchet(rng, .9, ((0, 26), (.5, 14), (.9, 6)), bigleg), 0, 0), (bp(shell(rng, 310, .3), 200, 2000), 0, -3), (clicks(rng, (0, .09, .16), .4, bigleg, .1), 1.75, -7), (sh(stridulate(rng, 1., glis(28, 11, 1.), (560, 980), 9), (0, 1), (1., .0)), 0, -10))); put(b, scatter(rng, NB, times(rng, NB, 7), leg, -10, 0, True), 0, -22, True); put(b, bp(loop(stridulate(rng, NB + 1.5, 17, (520, 1000), 6), NB), 250, 1800), 0, -21, True); put(b, rumble(rng, NB, 350, 1300), 0, -27, True); return b
def c_snap(rng):    # crack, the drum runs free, the nest rasps
    s = 3.4; return lay(s, (R(rng, "bone_break_neck_snap_crack_*", -5, .4, .5), 0, 0), (R(rng, "S_KU_Crush_FenceWood_*", -2, .5, .5), 0, 0), (sh(ratchet(rng, .75, ((0, 90), (.75, 14)), bigleg), (0, 1), (.75, .4)), .05, -2), (shell(rng, 150, .5), .6, -3), (sh(stridulate(rng, 2.5, glis(62, 17, 2.5), (380, 720, 1250), 10), (0, 0), (.2, 1), (1.4, .8), (2.5, 0)), .6, 0), (ratchet(rng, 1.2, ((0, 13), (1.2, 4))), 2., -9))
def string(rng, s, f, bend=0., d=1.):
    """One huge gut string that is plucked or drawn."""
    t = tt(s); fr = f * 2 ** (bend * np.exp(-t / .12) / 12); return pd.unit(sum(.8 ** i * osc(fr * (i + 1) * (1 + .0006 * (i + 1) ** 2)) * np.exp(-t * (1 + .35 * i) / d) for i in range(14)) * (1 - np.exp(-t / .004)))
def d_loop(rng):    # a tendon as thick as a tree hums at every pull
    b = pulls(lambda i: ((string(rng, 2.6, 98, 3, .8), 0, 0), (string(rng, 2.6, 147, -2, .6), .02, -6), (bell_curve(moan(rng, 1.5, ((0, 98), (.6, 117), (1.5, 98)), .75, .4, 12), .4), .25, -6))); put(b, loop(moan(rng, NB + 1.5, ((0, 98), (NB + 1.5, 98)), .7, .3, 10), NB), 0, -17, True); return space(b, rng, .5, .2, 60, 2000, True)
def d_snap(rng):    # the lowest string of the world breaks; long, falling, then the animal
    s = 3.4; return space(lay(s, (string(rng, 1.8, 73, 19, .5), 0, 0), (boom(rng, 96, .8, .12), 0, -1), (sh(hiss(rng, .6, ((0, 1600), (.6, 300)), .4), (0, 1), (.6, 0)), 0, -8), (sh(moan(rng, 2.5, ((0, 110), (.4, 208), (1.2, 175), (2.5, 65)), .72, .8, 12), (0, 0), (.2, 1), (1.4, .8), (2.5, 0)), .6, 0)), rng, 1., .35)
def e_loop(rng):    # a crane somewhere takes the strain on a steel cable
    b = pulls(lambda i: ((sh(bp(tape(k.raw("Crane_AO_%d" % (i + 1)), 1.4, (0, 4), (1., 9), (1.4, 5)), 250, 3000), (0, .7), (.02, 1), (1., .9), (1.4, 0)), 0, 0), (bp(R(rng, "metal_tin_impacts_deep_*", -2, .3), 200, 3000), 0, -2), (sh(hull(rng, 1.3, 0, 5, "metal_low_creak_squeak_*"), (0, 0), (.3, 1), (1.3, 0)), .15, -5), (ping(rng, 620, .5, .1), 1.45, -12))); put(b, bp(loop(motor(rng, NB + 1.5, (0, 3), name="engine_generator_loop_02"), NB), 200, 1500), 0, -17, True); return b
def e_snap(rng):    # the cable parts: laser-less twang of long wire, it lashes steel; the hull and the men in it groan
    s = 3.4; r = pd.unit(whip(rng, 3200, 350, .9, "metal_sheet_impacts_07")); w = r + pd.unit(sum(resonate(r, f, 25) / np.sqrt(f) for f in (311, 497, 811, 1290))); return space(lay(s, (R(rng, "bullet_impact_metal_heavy_*", -2, .6, .5), 0, 0), (w, .0, 0), (R(rng, "metal_sheet_impacts_*", -3, .9, .4), .16, -4), (R(rng, "metal_sheet_impacts_*", -1, .7, .4), .36, -8), (sh(hull(rng, 2.5, 2, -6), (0, 0), (.2, 1), (2.5, 0)), .6, -3), (ends(men(rng, 2.4, (98, 104, 147), bend=-6, rough=.4), .4), .65, 0)), rng, .5, .25)

_ = lambda *a: dict(zip(("name", "line", "made", "slots"), a))
D = {"calls": fam({
    "A": _("Drowned stag", "A wet throat as large as a barrel bellows across the city; the answer is much lower and swallows afterwards.", "goats played low, a synthetic throat, water", dict(small=a_c1, middle=a_c2, deep=a_c3)),
    "B": _("Singing bowls", "Someone rubs the rim of a glass far away and the note bends; a great bowl answers.", "rubbed glass, large room", dict(small=b_c1, middle=b_c2, deep=b_c3)),
    "C": _("Knocking code", "Quick knocks on something hollow, as beetles in timber; a slow heavy drum answers.", "hollow wood knocks, a rasp, large room", dict(small=c_c1, middle=c_c2, deep=c_c3)),
    "D": _("Whales over the roofs", "Clear gliding calls as of a whale, each rising and sinking; a very low one answers.", "gliding animal voice, large room", dict(small=d_c1, middle=d_c2, deep=d_c3)),
    "E": _("Wrong horns", "A dog, a train horn and a bell are copied by something that bends them out of tune.", "dog, train horns, bell, throats, large room", dict(small=e_c1, middle=e_c2, deep=e_c3))}, A=(55, 1000, 1.2), B=(110, 4000, 1.2), C=(90, 2800, 1.2), C_small=(380, 3200, 1.4), D=(40, 1800, 1.), E=(200, 2800, 1.2)),
"cord": fam({
    "A": _("Wet hawser", "A soaked rope tightens on every pull and water runs out of it; when it parts, the nest bellows through water.", "bow strings, water, flesh hits, goats played low", dict(loop=a_loop, snap=a_snap)),
    "B": _("Cable of glass", "Glass threads sing higher under the load and slip back; it breaks with a whip and the nest sinks in pitch as a bowl.", "rubbed and shattered glass", dict(loop=b_loop, snap=b_snap)),
    "C": _("Toothed winch", "It is pulled in tooth by tooth and lets go a little; when it breaks the teeth run free and the nest rasps.", "wood and leg taps in a ratchet, breaking bone, a rasp", dict(loop=c_loop, snap=c_snap)),
    "D": _("Lowest string", "A tendon as thick as a tree hums at each pull; it breaks with a long falling tone and the animal moans.", "a huge plucked string, gliding animal voice", dict(loop=d_loop, snap=d_snap)),
    "E": _("Steel cable", "A crane takes the strain; the cable breaks with a wiry twang, lashes steel, and hull and throats groan.", "crane, creaking steel, wire twang, throats", dict(loop=e_loop, snap=e_snap))}, A=(70, 1900, 1.2), A_loop=(170, 1900, 1.3), E_loop=(560, 5500, 1.5), D=(45, 1500, 1.1))}
