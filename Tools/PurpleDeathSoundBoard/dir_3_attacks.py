"""Agent 3: stings, worm bites, heavy attacks, mortar."""
from dir_3_base import *
D = {}
def grow_(L): return .1 + .9 * (tt(L) / L) ** 1.5

# ==== small stings: crawler 0.5 (dry, repeats), latcher 0.7 (steel, then pumping), lasher 0.8 (bite, then squeeze) =============
D["stings"] = dict(
    A=dict(name="Needle and pump", line="A needle punches through skin and squirts; the pump works in wet strokes, the snake bites and wrings.",
           made="meat hits, water, leather, a cracking bone", slots=dict(
        crawler=lambda r: mix(.5, (meat(r, 9, .07), 0, -4), (crack(r, 3, .04), 0, -6), (R(r, "bullet_impact_body_thump_0*", 0, .14), 0, -7), (squirt(r, .17, 1100, 3000), .035, -5)),
        latcher=lambda r: mix(.7, (R(r, "metal_tin_impacts_soft_0*", -7, .25), 0, -3), (meat(r, -2, .16), .0, -6),
                              *[(gulp(r, .17, 420 + 130 * i, 230 + 60 * i), .16 + .17 * i, -7 - i) for i in range(3)]),
        lasher=lambda r: mix(.8, (meat(r, -3, .22), 0, -3), (crack(r, -3, .12), .01, -9), (hide(r, .6, -13, 0) * hump(.6, .7), .13, -5), (crack(r, -8, .2), .56, -8)))),
    B=dict(name="Glass needle", line="A thin glass rod taps hard and stops dead; for the tank a vial fills, for the snake glass teeth creak shut.",
           made="struck and rubbed glass, ice", slots=dict(
        crawler=lambda r: mix(.5, (slab(r, 520 * r.uniform(.96, 1.04), .3, .045), 0, -3), (deep(r, 260, 130, .06, .25), 0, -8), (crunch(r, 3, .12), .045, -13)),
        latcher=lambda r: mix(.7, (slab(r, 205, .5, .1), 0, -3), (steel(r, 0, .1), 0, -9),
                              (vband(bubbles(r, .5, 26, 300, 900, 1.) + .3 * noise(r, .5), curve(.5, (0, 420), (.5, 1500)), .22) * turning(r, .5, 6, 6), .14, -8)),
        lasher=lambda r: mix(.8, (crunch(r, -4, .2), 0, -4), (slab(r, 330, .3, .06), 0, -6), (rub(r, curve(.6, (0, 240), (.55, 420)), .6, .8) * hump(.6, .8), .12, -9), (ice(r, -3, .2), .6, -6)))),
    C=dict(name="Mandibles", line="Two hard jaws click shut, twice; on a tank they rivet, the snake ratchets tighter.",
           made="hollow wood knocks, hard little clicks, a ratchet", slots=dict(
        crawler=lambda r: mix(.5, (husk(r, 10, .06), 0, -6), (legs(r, [0, .062], .2, 1300, 2600, .02), 0, -3), (husk(r, 0, .2), .062, -5), (rattle(r, .16, 70, 40, (700, 1500, 2700)) * D1(.16, .06), .062, -9)),
        latcher=lambda r: mix(.7, (husk(r, -3, .2), 0, -4), (legs(r, np.arange(.05, .62, .048), .7, 900, 1900, .01) * env(.7, (0, .6), (.3, 1), (.7, .3)), 0, -8),
                              *[(R(r, "metal_tin_impacts_soft_0*", 3, .05), t, -12) for t in np.arange(.05, .6, .096)]),
        lasher=lambda r: mix(.8, (husk(r, -5, .2), 0, -3), (legs(r, [0, .02], .1, 700, 1500, .015), 0, -8), (rattle(r, .62, 14, 70, (520, 1050, 2100)) * hump(.62, .8), .12, -5)))),
    D=dict(name="Deep croak", line="A short low croak with the stab; on a tank it swallows in pulses, the snake growls as it presses.",
           made="low throat, sub pressure, breath", slots=dict(
        crawler=lambda r: mix(.5, (throat(curve(.2, (0, 190), (.05, 125), (.2, 82)), .2, r, ((760, 1250, 2500), (380, 760, 1900)), 1.1, .7) * D1(.2, .055, .002), 0, -2), (deep(r, 190, 85, .07, .3), 0, -5), (breath(r, .2, (0, 900), (.2, 400)) * dec(np.ones(int(.2 * SR)), .05), 0, -10)),
        latcher=lambda r: mix(.7, (deep(r, 170, 62, .11, .5), 0, -2), *[(throat(curve(.15, (0, 95), (.15, 150)), .15, r, ((420, 800, 1900), (270, 600, 1500)), .5, .3) * hump(.15, .3), .17 + .17 * i, -6 - i) for i in range(3)]),
        lasher=lambda r: mix(.8, (deep(r, 200, 70, .1, .4), 0, -3), (throat(curve(.66, (0, 62), (.6, 118)), .66, r, ((400, 760, 1800), (620, 1200, 2300)), .7, .35) * hump(.66, .75), .1, -5)))),
    E=dict(name="Stolen tools", line="A bayonet stab with a rifle bolt in it; a rivet gun on the tank; a steel cable that winds tight round a gagged man.",
           made="struck steel, bolt clacks, pump, bent steel, a voice", slots=dict(
        crawler=lambda r: mix(.5, (bar(r, 640, .3, .07), 0, -4), (steel(r, 4, .09), 0, -5), (bar(r, 415, .25, .05), .075, -7), (R(r, "chair_frame_metal_creak_squeak_0[1-9]", -3, .07, hi=5000), .075, -8)),
        latcher=lambda r: mix(.7, (steel(r, -1, .2), 0, -4), *[(bar(r, 330 + 14 * i, .11, .035), .1 * i, -4 - .7 * i) for i in range(6)], *[(drum(r, 5, .07), .1 * i, -7 - .8 * i) for i in range(6)], *[(R(r, "S_ParisLiving_Pump", 4, .1, lo=200, start=8 + .3 * i), .055 + .11 * i, -13) for i in range(5)]),
        lasher=lambda r: mix(.8, (steel(r, -3, .2), 0, -4), (drum(r, 0, .2), 0, -5), (girder(r, .62, -3, 9) * hump(.62, .8), .1, -7), (pd.band(scream(r, -6, .4), 200, 900) * hump(.4, .4)[: len(scream(r, -6, .4))], .28, -10)))))

# ==== worm bites: burrower 1.2 (hooked round mouth), reclaimer 1.4 (plates crush steel), root runner 1.4 (spinning corkscrew) =====
def spin(x, r, a, b, depth=.9): return x * turning(r, len(x) / SR, a, b, depth)
D["worm_bites"] = dict(
    A=dict(name="Wet gullet", line="A round mouth chomps, chews twice and swallows; steel is crunched like a bone; the corkscrew churns mud.",
           made="meat, bones, scrap under mud, a gulp", slots=dict(
        burrower=lambda r: mix(1.2, (meat(r, -5, .3), 0, -2), (crack(r, -9, .25), .02, -8), (meat(r, -7, .2), .27, -6), (crack(r, -5, .15), .29, -10), (meat(r, -8, .2), .48, -9), (gulp(r, .5, 650, 170), .62, -6)),
        reclaimer=lambda r: mix(1.4, (meat(r, -9, .4), 0, -2), (scrap(r, -12, .5), .0, -6), (crack(r, -13, .3), .03, -6), (meat(r, -10, .4), .45, -4), (scrap(r, -11, .4), .47, -9), (gulp(r, .5, 420, 120), .85, -6)),
        rootrunner=lambda r: mix(1.4, (meat(r, -4, .25), 0, -4), (spin(suck(r, 1.3, -5, 1), r, 7, 13) * env(1.3, (0, .8), (.9, 1), (1.3, 0)), .03, -3), (spin(slop(r, -12, 1.), r, 7, 11), .05, -7), (crack(r, -7, .2), .5, -13)))),
    B=dict(name="Ring of glass teeth", line="A ring of glass hooks closes one after another and scrapes; black plates grind steel; a glass drill howls its way in.",
           made="thick glass, ice, rubbed glass", slots=dict(
        burrower=lambda r: mix(1.2, *[(slab(r, 230 * 1.17 ** i, .4, .07), .032 * i, -4 - .3 * i) for i in range(7)], (deep(r, 180, 80, .1, .4), 0, -6), (gritglass(r, .7, np.linspace(75, 25, int(.7 * SR))) * hump(.7, .2), .25, -8), (ice(r, -5, .3), .27, -8)),
        reclaimer=lambda r: mix(1.4, (slab(r, 128, .9, .16), 0, -2), (steel(r, -8, .5), 0, -7), (ice(r, -11, .8), .03, -5), (crunch(r, -9, .6), .3, -6), (crunch(r, -7, .5), .62, -8), (slab(r, 151, .5, .1), .62, -7), (rub(r, curve(.9, (0, 210), (.9, 120)), .9, .9) * hump(.9, .2), .3, -11)),
        rootrunner=lambda r: mix(1.4, (ice(r, -2, .25), 0, -5), (slab(r, 300, .3, .06), 0, -6), (spin(rub(r, curve(1.3, (0, 230), (.35, 390), (1., 430), (1.3, 260)), 1.3, .7), r, 11, 17, .7) * env(1.3, (0, .7), (.2, 1), (.9, .8), (1.3, 0)), .02, -4), (spin(crunch(r, 0, .3), r, 12, 12), .3, -11), (shards(r, .8, 24, 1400, 5000), .15, -13)))),
    C=dict(name="Rasping radula", line="Hundreds of small hooks file the flesh away; beaks snip a plate to scraps; a ratchet spins faster and faster.",
           made="files, clicks, cracking twigs, snipped tin", slots=dict(
        burrower=lambda r: mix(1.2, (husk(r, -6, .25), 0, -4), *[(rattle(r, .26, 95 - 12 * i, 40, (700 - 60 * i, 1500, 2600)) * hump(.26, .25), .02 + .3 * i, -4 - 2 * i) for i in range(3)], (reeds(r, -5, .5), .1, -10)),
        reclaimer=lambda r: mix(1.4, (husk(r, -10, .4), 0, -3), (R(r, "S_KU_Crush_FenceWood_*", -8, .14, hi=5000), 0, -6), (legs(r, np.concatenate([.13 * i + np.array([0, .018, .034, .047]) for i in range(1, 9)]), 1.3, 380, 1100, .018), .0, -3), *[(R(r, "metal_tin_impacts_soft_0*", r.uniform(-8, 0), .12), t, -9 - 6 * t) for t in np.cumsum(r.uniform(.06, .15, 9))]),
        rootrunner=lambda r: mix(1.4, (husk(r, -2, .2), 0, -5), (legs(r, np.concatenate([[0], .03 + quicker(1.0, .11, .018, 0, 1.07)]), 1.4, 800, 1700, .012), 0, -5), (rattle(r, 1.1, 18, 120, (500, 1100, 2300)) * hump(1.1, .75), .1, -7), (reeds(r, -7, .4), .95, -9)))),
    D=dict(name="Vacuum maw", line="Something huge gapes and the air itself is swallowed; a hull is crushed by deep water; a whirlpool opens.",
           made="breath, pressure, a low call, creaking hull", slots=dict(
        burrower=lambda r: abyss(mix(1.2, (deep(r, 210, 58, .16, .8), 0, -2), (breath(r, .5, (0, 1700), (.5, 240)) * dec(np.ones(int(.5 * SR)), .2), .0, -7), (whale(.8, [(0, 150), (.25, 105), (.8, 52)], r, 9, .75, .7) * hump(.8, .15), .16, -5)), r, .25, .2),
        reclaimer=lambda r: mix(1.4, (deep(r, 120, 38, .3, 1.2, 5), 0, -2), (cut(k.pitched(on(k.raw("metal_low_creaking_ship_structure_01")[int(3.6 * SR):]), -2), 1.2), .05, -4), (whale(1.1, [(0, 132), (.4, 96), (1.1, 58)], r, 10, .85, .9) * hump(1.1, .2), .15, -7), (breath(r, 1., (0, 500), (1., 150)) * hump(1., .2), .1, -11)),
        rootrunner=lambda r: mix(1.4, (deep(r, 160, 70, .12, .5), 0, -4), (spin(breath(r, 1.35, (0, 260), (.5, 620), (1.0, 700), (1.35, 220), width=.4), r, 5, 9, .85) * env(1.35, (0, .8), (.6, 1), (1.35, 0)), 0, -4), (spin(whale(1.3, [(0, 70), (.6, 128), (1., 134), (1.3, 60)], r, 8, .75, .3), r, 5, 9, .6) * hump(1.3, .5), .04, -6)))),
    E=dict(name="Iron jaws", line="A steel trap slams and something in it screams; a wagon is crushed; a starter motor turns the drill until it chokes.",
           made="steel trap, scrap metal, starter motor, a voice", slots=dict(
        burrower=lambda r: mix(1.2, (steel(r, -4, .3), 0, -3), (bar(r, 372, .8, .22), 0, -4), (bar(r, 505, .6, .16), .028, -6), (R(r, "goat_call_0*", -13, .8, hi=2500), .14, -6), (girder(r, .5, 0, -5) * hump(.5, .3), .55, -11)),
        reclaimer=lambda r: mix(1.4, (R(r, "HeavyMetalObj_Collapse_[13]", -2, .5, hi=5000), 0, -2), (drum(r, -9, .8), 0, -3), (scrap(r, -3, .35), .42, -5), (scrap(r, -6, .35), .78, -7), (girder(r, .9, -5, -11) * hump(.9, .3), .4, -9)),
        rootrunner=lambda r: mix(1.4, (steel(r, 0, .25), 0, -4), (spin(engine(r, 1.35, (0, 5), (.25, 15), (.8, 13), (1.2, 2), (1.35, -6)), r, 9, 14, .5) * env(1.35, (0, 1), (1.1, .8), (1.35, 0)), 0, -3), (pd.band(k.seamless(k.raw("knife_cutting_metal_02_loop"), 1.2, .1), 500, 4500) * hump(1.2, .4), .05, -8)))))

# ==== ram 0.8: three in a row 0.6 s apart are one drill (turns = whole numbers in 0.6 s); quill 1.6: rivals a tank gun =========
def drill(x, r, turns, depth=.75, sharp=2.):
    """The sound turns `turns` times in 0.6 s and fades between 0.58 and 0.8 s, so the next blow takes over in step."""
    L = .8; y = fit(x, L) * turning(r, L, turns / .6, turns / .6, depth, sharp); return y * env(L, (0, .75), (.05, 1), (.55, .9), (.8, 0))
D["heavy_attacks"] = dict(
    A=dict(name="Horn and sinew", line="The horn chews into wet rock; the Walker lets go of a giant sinew that has been drawn to its limit.",
           made="meat, ground rock, bow release, bone, leather crack", slots=dict(
        ram=lambda r: mix(.8, (meat(r, -9, .16), 0, -9), (drill(grains(R(r, "S_KU_Crush_Rock_*", -9, 1.2), r, .8, .07, 130, 1., (-4, 2)), r, 5, .7), 0, -2), (drill(grains(R(r, "footstep_gravel_slide_*", -10, .5), r, .8, .06, 90, 1., (-3, 3)), r, 5, .7), 0, -7),
                            *[(crack(r, -11, .09), .12 * i, -8 - 3 * (i > 4)) for i in range(6)]),
        quill=lambda r: abyss(mix(1.6, (R(r, "bow_crossbow_arrow_shoot_type1_0*", -7, .5), 0, -1), (crack(r, -4, .2), 0, -3), (meat(r, -6, .2), 0, -5), (R(r, "bow_crossbow_arrow_shoot_type2_0*", 4, .2, lo=250), 0, -5),
                              (pluck(r, 104, 1.5, .7, 5) * (1 + .5 * osc(curve(1.5, (0, 23), (1.5, 9)))), .0, 1), (hide(r, .7, -4, -14) * turning(r, .7, 19, 11, .6) * D1(.7, .3), .12, -10)), r, .25, .1))),
    B=dict(name="Obsidian", line="Glass teeth chip at the wall in uneven bites and splinters fall; the quill leaves with a double crack of a glass block and rings on.",
           made="struck and rubbed thick glass, cracking ice, shards", slots=dict(
        ram=lambda r: mix(.8, *[x for t, f, g in ((0, 250, 0), (.13, 410, -3), (.205, 340, -5), (.375, 290, -1), (.47, 455, -4)) for x in ((crunch(r, r.uniform(-2, 3), .07), t, g - 3), (slab(r, f, .16, .03), t, g - 3), (shards(r, .16, 9, 1300, 4200, 1.5, .025), t + .015, g - 12))],
                            (gritglass(r, .75, 38, (480, 1020, 2300)) * env(.75, (0, .5), (.55, 1), (.75, 0)), 0, -15), (shards(r, .2, 8, 1300, 3500, 1.5, .03), .58, -14)),
        quill=lambda r: abyss(mix(1.6, (ice(r, 1, .12), 0, -3), (slab(r, 655, 1.1, .3), 0, -1), (slab(r, 236, 1.3, .42), .0, 0), (crunch(r, 2, .1), .048, -3), (slab(r, 880, .6, .12), .048, -4), (slab(r, 157, 1., .2), .048, -3),
                              (rub(r, curve(1.4, (0, 1750), (.25, 980), (1.4, 700)), 1.4, .25) * D1(1.4, .5), .06, -7), (shards(r, 1.1, 26, 1300, 5500), .12, -14)), r, .3, .08))),
    C=dict(name="Bone rattle", line="A gear of hard plates ticks round; six dry snaps in a tenth of a second throw the quill and all other quills rattle after it.",
           made="hollow wood, clicks, whip, dry rattle", slots=dict(
        ram=lambda r: mix(.8, (husk(r, -9, .3), 0, -4), (legs(r, np.arange(0, .72, .05), .8, 480, 1000, .016) * env(.8, (0, .8), (.6, 1), (.8, 0)), 0, -5), (drill(rattle(r, .8, 60, 60, (650, 1300, 2300)), r, 6), 0, -8), (drill(np.tile(R(r, "S_KU_Crush_Stump_*", -6, .4), 3), r, 6), 0, -8)),
        quill=lambda r: abyss(mix(1.6, *[(husk(r, -4 + 2.2 * i, .14), t, 1 - .9 * i) for i, t in enumerate((0, .021, .044, .07, .1, .135))], *[(R(r, "S_KU_Crush_FenceWood_[13]", -6 + 2 * i, .05), t, -2 - i) for i, t in enumerate((0, .021, .044, .07, .1, .135))],
                              (R(r, "whoosh_weapon_knife_swing_0*", -4, .25), .02, -7), (rattle(r, 1.4, 42, 11, (760, 1500, 2700)) * D1(1.4, .5, .02), .16, -5), (legs(r, many(r, 1.25, 40, 1.8), 1.25, 700, 1500, .012), .17, -6)), r, .2, .05))),
    D=dict(name="Tail slap", line="A growl that pulses as it bores; the shot is a whale's tail on water, and the valley answers.",
           made="low throat, pressure, water slap, long echo", slots=dict(
        ram=lambda r: mix(.8, *[(deep(r, 130, 60, .06, .3), .15 * i, -4 - .7 * i) for i in range(4)], (drill(throat(58 + 6 * np.sin(TAU * tt(.8) / .6 * 4), .8, r, ((380, 700, 1700), (460, 820, 1900)), .8, .3), r, 4, .8), 0, -4)),
        quill=lambda r: echo(mix(1.6, (deep(r, 340, 44, .28, 1.5, 6), 0, 0), (R(r, "water_splash_object_body_0*", -12, .3, hi=4500), 0, -5), (breath(r, .4, (0, 2600), (.4, 300)) * D1(.4, .05), 0, -3), (whale(1.3, [(0, 260), (.25, 150), (1.3, 74)], r, 9, .75, .4) * D1(1.3, .5, .02), .03, -5)), (.42, -9, 900), (.95, -14, 500)))),
    E=dict(name="Steam and steel", line="A worn gearbox grabs, slips and races, and grabs again; the Walker fires with the slam of a row of wagons, buffer after buffer, and a torn horn flies off with the quill.",
           made="engine, gears, steel drums, wagon buffers, train horn", slots=dict(
        ram=lambda r: mix(.8, *[(bar(r, f, .3, .07), t, g) for t, f, g in ((0, 208, 0), (0, 331, -4), (.34, 208, -2), (.34, 331, -6))], *[(steel(r, 2, .07), t, g) for t, g in ((0, -3), (.34, -5))],
                            *[(bar(r, (250 + 190 * q) * r.uniform(.94, 1.06), .05, .012), t0 + d * q, -7 + 3 * q) for t0, d in ((.12, .2), (.45, .2)) for q in np.linspace(0, 1, 11) ** .75],
                            (engine(r, .8, (0, 5), (.12, 5), (.31, 13), (.34, 5), (.45, 5), (.64, 13), (.8, 9), name="S_Engine_GasHeavy_*") * env(.8, (0, .6), (.3, 1), (.34, .5), (.6, 1), (.8, 0)), 0, -5)),
        quill=lambda r: abyss(mix(1.6, (drum(r, -9, .5), 0, 0), (steel(r, -4, .4), 0, 0), (bar(r, 168, 1.5, .4), 0, 0), (bar(r, 447, 1.2, .2), 0, -2), *[(bar(r, 298 - 9 * i, .3, .06), t, -7 - 1.5 * i) for i, t in enumerate((.16, .31, .45, .58, .70, .81))], *[(steel(r, -1, .05), t, -13 - 1.5 * i) for i, t in enumerate((.16, .31, .45, .58, .70, .81))], (deep(r, 240, 70, .1, .5), 0, -4), (fit(cut(k.glide(horn(r, 7, .8), 2, -10), .9), .9) * D1(.9, .4), .05, -4)), r, .3, .08))))

# ==== Mortar Bloom: throw 1.3, descent 1.2 (ends on the burst), burst 2.0 ==========================================================
D["mortar"] = dict(
    A=dict(name="Spit and splat", line="It hawks up a pod and spits; the bag flaps down, bursts small and wet, and new throats start to gulp and stretch.",
           made="mud, meat, water, leather flaps", slots=dict(
        throw=lambda r: mix(1.3, (gulp(r, .3, 240, 900), 0, -3), (meat(r, -6, .3), .0, -3), (R(r, "whoosh_weapon_spin_0*", -5, .5), .08, -8), (suck(r, .7, -3, -11) * hump(.7, .15), .28, -9), (drops(r, .7, 8), .5, -15)),
        descent=lambda r: (np.tile(pd.unit(R(r, "S_ParisLiving_Flag", -5, 1.3, start=15.5)), 1)[: int(1.2 * SR)] * turning(r, 1.2, 8, 17, .85, 1.5) * env(1.2, (0, .12), (.6, .4), (1.2, 1)) + .5 * suck(r, 1.2, -9, 5)[: int(1.2 * SR)] / 1. * env(1.2, (0, .02), (1.2, .5))),
        burst=lambda r: mix(2., (meat(r, -1, .3), 0, -1), (squirt(r, .6, 1900, 380), 0, -3), (R(r, "footstep_water_land_0*", -4, .6), 0, -4), *[(gulp(r, .24, 260 + 45 * i, 620 + 90 * i), t, -8 - .5 * i) for i, t in enumerate((.42, .66, .85, 1.02, 1.17, 1.3))], (hide(r, 1.1, -6, 4) * hump(1.1, .7), .8, -11)))),
    B=dict(name="Glass float", line="A cork leaves a huge bottle; the pod tumbles down humming and chattering on every turn, shatters, and small crystals keep growing.",
           made="bottle pop, humming and chattering glass, wind, shattering", slots=dict(
        throw=lambda r: mix(1.3, (vband(noise(r, .5), curve(.5, (0, 170), (.04, 330), (.5, 300)), .16) * dec(np.ones(int(.5 * SR)), .08), 0, -2), (deep(r, 210, 110, .1, .5), 0, -5), (slab(r, 410, .5, .07), .0, -8), (rub(r, curve(1.1, (0, 520), (.4, 830), (1.1, 900)), 1.1, .2) * dec(np.ones(int(1.1 * SR)), .3, .04), .06, -8)),
        descent=lambda r: (lambda turn: mix(1.2, (rub(r, curve(1.2, (0, 560), (.5, 500), (1.2, 330)) * (1 + .09 * np.sin(turn) + .05 * smooth(r, 57600, 6, 25)), 1.2, 1.3) * (.12 + .88 * (.5 + .5 * np.cos(turn)) ** 2) * (1 + .5 * smooth(r, 57600, 8, 40)) * grow_(1.2), 0, -4),
                                (vband(noise(r, 1.2), 900 + 500 * np.cos(turn), .5) * (.2 + .8 * (.5 + .5 * np.cos(turn - .6)) ** 2) * grow_(1.2), 0, -5), *[(crunch(r, r.uniform(-3, 4), .06), t, -15 + 9 * t) for t in np.interp(np.arange(1, 11) * TAU - .5, turn, tt(1.2)) if .02 < t < 1.17],
                                *[(slab(r, r.uniform(380, 700), .09, .02), t + .02, -16 + 9 * t) for t in np.interp(np.arange(1, 11) * TAU - 1., turn, tt(1.2)) if .02 < t < 1.15]))(TAU * np.cumsum(np.linspace(4.5, 12, 57600)) / SR),
        burst=lambda r: mix(2., (crunch(r, -1, .35), 0, -1), (slab(r, 330, .6, .1), 0, -3), (deep(r, 210, 100, .06, .3), 0, -8), (shards(r, .7, 45, 1100, 5200, 2.5, .06), .01, -7), *[(slab(r, 392 * 2 ** (i / 6), .5, .09), t, -9 - .4 * i) for i, t in enumerate((.5, .72, .9, 1.05, 1.18, 1.3, 1.4))], (rub(r, curve(1.4, (0, 392), (1.4, 880)), 1.4, .5) * hump(1.4, .7), .5, -10)))),
    C=dict(name="Seed pod", line="A spring leg flicks it off; the pod rattles louder as it nears and pops, and hundreds of seeds hop over the ground.",
           made="snapped twigs, husks, rattles, falling seeds", slots=dict(
        throw=lambda r: mix(1.3, (husk(r, -6, .3), 0, -2), (R(r, "S_KU_Crush_FenceWood_[13]", -2, .25, hi=6000), 0, -5), (rattle(r, 1.1, 60, 28, (480, 1000, 2100)) * dec(np.ones(int(1.1 * SR)), .3, .02), .05, -7), (legs(r, [.52, .6], .8, 700, 1300, .015), 0, -13)),
        descent=lambda r: mix(1.2, (legs(r, quicker(1.2, .13, .02, 0, 1.07), 1.2, 600, 1900, .012) * env(1.2, (0, .15), (1.2, 1)), 0, -5), (rattle(r, 1.2, 22, 90, (560, 1200, 2500)) * env(1.2, (0, .05), (.7, .3), (1.2, 1)), 0, -6)),
        burst=lambda r: mix(2., (husk(r, -11, .4), 0, -2), (R(r, "S_KU_Crush_FenceWood_1", -4, .16), 0, -2), (legs(r, many(r, 1.8, 75, 2.2), 1.9, 600, 2200, .016), .04, -3), *[(husk(r, 5 - i, .08), .55 + .19 * i, -9 - i) for i in range(6)]))),
    D=dict(name="Blowhole", line="A great blast of breath sends it up; a moan sinks towards you; it goes off like a charge under water.",
           made="breath, a sinking call, underwater boom, bubbles", slots=dict(
        throw=lambda r: abyss(mix(1.3, (breath(r, .9, (0, 420), (.06, 1300), (.9, 380)) * dec(np.ones(int(.9 * SR)), .18, .004), 0, -2), (deep(r, 140, 72, .16, .7), 0, -4), (whale(.7, [(0, 105), (.12, 175), (.7, 88)], r, 8, .7, .5) * dec(np.ones(int(.7 * SR)), .22), 0, -7)), r, .4, .3),
        descent=lambda r: mix(1.2, (whale(1.2, [(0, 330), (.4, 280), (1.2, 105)], r, 7, .65, .25) * env(1.2, (0, .12), (.6, .4), (1.2, 1)), 0, -3), (breath(r, 1.2, (0, 700), (1.2, 260)) * env(1.2, (0, .05), (1.2, 1)), 0, -9)),
        burst=lambda r: abyss(mix(2., (deep(r, 210, 40, .35, 1.6, 6), 0, 0), (pd.band(noise(r, 1.2), 90, 700) * dec(np.ones(int(1.2 * SR)), .22), 0, -4), (bubbles(r, 1.7, 70, 160, 800, 1.5), .15, -9)), r, .6, .4, 1200))),
    E=dict(name="Stolen artillery", line="A tube coughs with a human throat; the pod comes down in a loose steel skin that flaps and rattles harder and harder; a boiler tears open and the steam has voices in it.",
           made="steel tube, a cough, flapping tin, aircraft rattle, boiler plate, voices", slots=dict(
        throw=lambda r: mix(1.3, (drum(r, -3, .7), 0, -2), (throat(curve(.35, (0, 170), (.35, 75)), .35, r, ((700, 1150, 2400), (400, 900, 2100)), .5, .7) * dec(np.ones(int(.35 * SR)), .09, .004), 0, -3), (sheet(r, -7, .9), .02, -10), (cut(k.glide(horn(r, 0, .6), 0, 6), .6), .1, -13)),
        descent=lambda r: mix(1.2, (tape(np.concatenate([R(r, "metal_tin_impacts_wobble_bend_0*", 6, .4) for _ in range(6)]), 1.2, (0, 7), (.5, 5), (1.2, 0)) * turning(r, 1.2, 15, 27, .55) * grow_(1.2), 0, -4), (cut(np.concatenate([R(r, "metal_tin_impacts_wobble_bend_0*", 11, .085, lo=350, tail=.1) for _ in range(5)]), .4, .01) * np.linspace(.15, 1, 19200), .8, 0),
                                (pd.band(tape(k.raw("S_BerlinSpot_FuselageRattle"), 1.2, (0, 0), (1.2, 7), start=1.6), 250, 5000) * turning(r, 1.2, 15, 27, .8) * grow_(1.2), 0, -5), (pd.band(tape(k.raw("S_ParisLiving_Flag"), 1.2, (0, 0), (1.2, 6), start=15.5), 200, 3500) * grow_(1.2), 0, -14),
                                (bar(r, 520, .3, .06), .3, -11), (bar(r, 520, .3, .06), .62, -8), (bar(r, 520, .3, .06), .88, -5), (bar(r, 520, .14, .06), 1.05, -3), *[(sheet(r, -2 + i, .12), t, -13 + 2 * i) for i, t in enumerate((.42, .68, .86, .98, 1.07))]),
        burst=lambda r: mix(2., (R(r, "HeavyMetalObj_Collapse_2", -2, 1.4, hi=6000), 0, -2), (drum(r, -8, 1.), 0, -1), (sheet(r, -4, 1.2), .0, -5), (talk(fit(np.concatenate([scream(r, -7, 1.1), scream(r, -9, 1.)]), 1.9), pd.band(noise(r, 1.9), 250, 5000)) * dec(np.ones(int(1.9 * SR)), .6, .02), .05, -6), (scrap(r, -3, .8), .7, -13)))))
D = voiced(D, {"heavy_attacks/A/quill": "low", "heavy_attacks/B/quill": .7, "heavy_attacks/B/ram": .8, "heavy_attacks/E/ram": 1., "heavy_attacks/C/quill": 1., "heavy_attacks/E/quill": .65, "heavy_attacks/D/quill": "low", "mortar/D/burst": .6, "worm_bites/D/reclaimer": .3})
if __name__ == "__main__": render("dir_3_attacks", sys.argv[1:])
