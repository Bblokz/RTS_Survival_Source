"""Rows move_legs, move_worms."""
from dir_4_core import *
M = "footstep_mud_walk_*|footstep_mud_run_*"

# ============================================================ LEGS
say("move_legs", "A", "Wet feet", "Small points prick into wet flesh and pull out again; the big ones sink in, strain and squelch.", "mud footsteps, leather, bones, water in a skin")
say("move_legs", "B", "Glass stilts", "Dull glass feet on stone; the Ram's black plates grind over each other, the Burster is a bottle that glugs as it runs.", "thick struck glass, ice, stone, gulping bottle")
say("move_legs", "C", "Dry legs", "Hard hollow legs tick and scrape; the Ram is a hundred legs running in waves, the Walker shakes its quills at every step.", "hollow taps, reeds, wood, gravel")
say("move_legs", "E", "Soldiers' gear", "Mess tins, spoons and hinges that were swallowed clank along in a creature's gait; the Burster is a fuel can that pants.", "tin, spoons, door hinges, tank tracks, breath, water")


@snd("move_legs", "A", "crawler")
def f(r):
    s = buf(6); H = pack(r, 6, 6, (11, 16), 3)
    play(s, r, H, lambda g: R(g, M, g.uniform(5, 10), .07, 350, 6000)); s = pd.unit(s)
    b = buf(6); play(b, r, H[::4], lambda g: R(g, "bullet_impact_body_flesh_*", g.uniform(5, 9), .06, 200, 3000)); s += .5 * pd.unit(b)
    b = buf(6); lay(b, r, r.uniform(.1, 5.9, 16), lambda g: k.glide(R(g, "foley_leather_stretch_couch_chair_*", 8, .16, 500, 5000), 0, 4), None, True); s += .22 * pd.unit(b)
    floor(s, r, -44); return s


@snd("move_legs", "A", "ram")
def f(r):
    s = buf(6)
    for i in range(6):
        t = .15 + i + r.uniform(-.04, .04); heavy = -1.5 * (i % 2)
        put(s, R(r, "footstep_mud_land_*", r.uniform(-9, -6), .55, 35, 2500), t, heavy, True)
        put(s, R(r, "bullet_impact_body_thump_*", -5), t + .01, heavy - 3, True)
        put(s, R(r, "footstep_water_splash_heavy_wading_*", -9, .4, 90, 1600), t + .06, -10, True)
        x = R(r, "foley_leather_stretch_couch_chair_01|foley_leather_stretch_couch_chair_1*", -9, .6, 120, 2600, start=False)
        put(s, k.glide(x, -2, 3), t + .44, -13, True)
    floor(s, r, -42, 60, 700); return s


@snd("move_legs", "A", "walker")
def f(r):
    s = buf(6)
    for i in range(8):
        t = .12 + .75 * i; a = (0, -2, -1, -3)[i % 4]
        put(s, R(r, "footstep_mud_land_*", r.uniform(-7, -4), .35, 40, 1500), t, a, True)
        put(s, R(r, "bullet_impact_wood_heavy_*", -3 + i % 3, .2), t, a - 7, True)
        put(s, R(r, "footstep_mud_walk_*", 0, .2, 250, 3000), t + .2, a - 11, True)                       # the foot comes out
        x = R(r, "bow_crossbow_arrow_draw_stretch1_*|bow_crossbow_arrow_draw_stretch2_*", -6, .4, 150, 3000, start=False)
        put(s, k.fade(x, .1, .06), t + .26, a - 11, True)
        put(s, R(r, "bone_break_neck_snap_crack_02|bone_break_neck_snap_crack_04", -7, .08, 200, 3500), t + .31, a - 13, True)
    floor(s, r, -42); return s


@snd("move_legs", "A", "burster")
def f(r):
    s = buf(4.8)
    for i in range(12):
        t = .1 + .4 * i + r.uniform(-.015, .015); a = -2.5 * (i % 2)
        put(s, R(r, "footstep_mud_run_*", -6, .15, 60, 1300), t, a - 5, True); put(s, R(r, "bullet_impact_body_flesh_*", -3, .1, 100, 1500), t + .085, a - 8, True)
        x = np.concatenate([R(r, "water_splash_object_body_*|footstep_water_splash_heavy_wading_*", r.uniform(-12, -9), .3, start=False) for _ in range(2)])[: int(.4 * SR)]     # the fluid swings to the other end of the bag
        n = len(x); put(s, tract(x, np.geomspace(230, 640, n) if i % 2 else np.geomspace(600, 230, n), .45) * np.hanning(n) ** .6, t + .04, a, True)
    floor(s, r, -40, 100, 900); return s


@snd("move_legs", "B", "crawler")
def f(r):
    s = buf(6); H = pack(r, 6, 6, (10, 15), 2, .25)
    play(s, r, H, ding(850, 2400, .016)); s = pd.unit(s)
    b = buf(6); play(b, r, H[::3], rec("footstep_ice_crunchy_land_*", 9, .05, 500, 5000)); s += .4 * pd.unit(b)
    s = space(s, r, .08, .12, 300, 4000, ring=True); floor(s, r, -44); return s


@snd("move_legs", "B", "ram")
def f(r):
    s = buf(6)
    for i in range(5):
        t = .2 + 1.2 * i
        for j in range(6):                                                                      # the plates close from front to back
            put(s, glass(r, 170, 420, .05), t + .055 * j + r.uniform(0, .02), -3 - 1.7 * j, True)
        put(s, R(r, "metal_drum_impact_thud_*", -7, .5, 40, 900), t, -4, True); put(s, R(r, "S_KU_Crush_Rock_*", -5, .35), t + .02, -9, True)
        x = R(r, "footstep_concrete_slide_*", -10, .7, 120, 2600); x = k.seconds(x, .62, r)
        put(s, k.fade(x, .15, .2), t + .5, -9, True)
    floor(s, r, -40, 80, 900); return s


@snd("move_legs", "B", "walker")
def f(r):
    s = buf(6)
    for i in range(8):
        t = .12 + .75 * i; a = (0, -2, -1, -3)[i % 4]
        put(s, glass(r, 210, 300, .075), t, a, True); put(s, glass(r, 480, 700, .05), t + .012, a - 6, True)
        put(s, R(r, "footstep_ice_crunchy_land_*", -4, .25), t, a - 5, True)
        put(s, shards(r, .45, 16, 1400, 4200, 1.6, .022), t + .05, a - 13, True)                 # the quills on its back shiver
    s = space(s, r, .25, .18, 200, 2500, ring=True); floor(s, r, -42); return s


@snd("move_legs", "B", "burster")
def f(r):
    s = buf(4.8)
    for i in range(12):
        t = .1 + .4 * i + r.uniform(-.015, .015); a = -2 * (i % 2)
        put(s, glass(r, 330, 460, .03), t, a - 3, True); put(s, glass(r, 500, 640, .022), t + .09, a - 8, True)
        for j in range(3):                                                                       # air goes up through the neck of the bottle
            d = r.uniform(.05, .09); f0 = r.uniform(190, 330) * (1 + .2 * j); n = int(d * SR); q = np.arange(n) / n
            x = osc(f0 * (1 + .5 * q), "sine") + .5 * tract(r.normal(0, 1, n), f0 * 2.4 * (1 + q), .3)
            put(s, x * np.sin(np.pi * q) ** .8, t + .1 + .075 * j + r.uniform(0, .02), a - 2 - 2 * j, True)
        put(s, R(r, "water_splash_small_item_*", -8, .25, 200, 2500), t + .05, a - 9, True)
    floor(s, r, -40); return s


@snd("move_legs", "C", "crawler")
def f(r):
    s = buf(6); H = pack(r, 6, 6, (13, 19), 3, .15)
    play(s, r, H, lambda g: chitin(g, 900, 3400, .005)); s = pd.unit(s)
    b = buf(6); play(b, r, H[::5], rec("S_KU_Crush_Reeds_*", 3, .1, 700, 6000)); s += .35 * pd.unit(b)
    b = buf(6); play(b, r, H[1::3], lambda g: knock(g, g.uniform(420, 800), .012)); s += .5 * pd.unit(b)
    floor(s, r, -44, 300, 4000); return s


@snd("move_legs", "C", "ram")
def f(r):
    s = buf(6); w = wave(6, 8, 1.4)                                                              # eight waves run along the legs
    s += cloud(r, 6, 14 + 90 * w, lambda g: knock(g, g.uniform(260, 700), .014), .15 + w, True)
    s += .45 * cloud(r, 6, 6 + 60 * w, lambda g: chitin(g, 900, 2600, .005), w, True)
    for i in range(4): put(s, R(r, "bullet_impact_wood_heavy_*", -7, .5), .35 + 1.5 * i, -7, True); put(s, knock(r, r.uniform(78, 96), .09), .35 + 1.5 * i, -6, True)
    put(s, grains(R(r, "footstep_gravel_slide_*", -6), r, 6, .12, 30, 1, (-3, 2), True) * (.25 + w), 0, -13, True); floor(s, r, -40); return s


@snd("move_legs", "C", "walker")
def f(r):
    s = buf(6)
    for i in range(8):
        t = .12 + .75 * i; a = (0, -2, -1, -3)[i % 4]
        put(s, knock(r, r.uniform(150, 185), .045), t, a, True); put(s, R(r, "bullet_impact_wood_light_*", -2, .2), t, a - 4, True); put(s, chitin(r, 1200, 2200, .008), t + .008, a - 8, True)
        g = env(.5, (0, 0), (.06, 1), (.2, .5), (.5, 0)); rate = env(.5, (0, 48), (.5, 17))
        b = buf(.5); lay(b, r, regular(rate), lambda q: pd.band(chitin(q, 800, 2100, .01), 500, 5000), g); put(s, b, t + .07, a - 9, True)
        put(s, k.seconds(R(r, "S_KU_Crush_Reeds_*", -3, .5, 400, 4000), .3, r) * np.hanning(int(.3 * SR)), t + .38, a - 15, True)
    floor(s, r, -42); return s


@snd("move_legs", "C", "burster")
def f(r):
    s = buf(4.8); H = pack(r, 4.8, 1, (12, 13), 1, 1)
    for i in range(12):
        t = .1 + .4 * i + r.uniform(-.012, .012); a = -2 * (i % 2)
        b = buf(.3); lay(b, r, .3 * r.uniform(0, 1, 60) ** 1.7, lambda q: knock(q, q.uniform(500, 1500), .006)); put(s, pd.band(b, 250, 5000), t + .02, a, True)   # the seeds fall to the front of the bag
        for j in range(3): put(s, chitin(r, 700, 1600, .009), t + .055 * j, a - 5 - 2 * j, True)
        put(s, R(r, "foley_sports_bag_movements_*", -5, .3, 100, 2200), t + .1, a - 8, True)
    floor(s, r, -40); return s


@snd("move_legs", "E", "crawler")
def f(r):
    s = buf(6); H = pack(r, 6, 6, (9, 14), 2, .2)
    play(s, r, H, lambda g: R(g, "metal_tin_impacts_soft_*", g.uniform(4, 11), .07, 300, 6000)); s = pd.unit(s)
    b = buf(6); play(b, r, H[::3], lambda g: R(g, "knife_hit_small_*", g.uniform(-9, -4), .07, 500, 6500)); s += .55 * pd.unit(b)
    b = buf(6); play(b, r, H[1::4], lambda g: R(g, "footstep_concrete_slide_01|footstep_concrete_slide_02|footstep_concrete_slide_04", 3, .08)); s += .5 * pd.unit(b)
    floor(s, r, -44); return s


@snd("move_legs", "E", "ram")
def f(r):
    s = buf(6); w = wave(6, 6, .8, -.06)
    put(s, L("S_Medium_Tank_Driving_Slow", 6, -3, 9) * (.35 + w), 0, -5, True)                      # the tracks go, but in lurches
    for i in range(6):
        t = .15 + i
        put(s, R(r, "metal_drum_impact_thud_*", -6, .7), t, -1.5 * (i % 2), True); put(s, R(r, "metal_sheet_impacts_*", -8, .5, 90, 3000), t + .03, -7, True)
        put(s, k.fade(R(r, "metal_low_creak_squeak_*", -5, .5, 120, 2500, start=False), .12, .15), t + .45, -11, True)
    return s


@snd("move_legs", "E", "walker")
def f(r):
    s = buf(6)
    for i in range(8):
        t = .12 + .75 * i; a = (0, -2, -1, -3)[i % 4]
        put(s, R(r, "metal_tin_impacts_deep_*", -4, .4), t, a, True); put(s, R(r, "footstep_concrete_slide_01|footstep_concrete_slide_04", -5, .15), t, a - 6, True)
        x = k.fade(R(r, "door_A_creak_*|door_old_wooden_squeak_*", (-7, -4, -9, -5)[i % 4], .36, 150, 2800, start=False), .08, .08)
        put(s, x, t + .3, a - 9, True); put(s, R(r, "chair_frame_metal_creak_squeak_01|chair_frame_metal_creak_squeak_03", -6, .12, 200, 3000), t + .24, a - 13, True)
    floor(s, r, -42); return s


@snd("move_legs", "E", "burster")
def f(r):
    s = buf(4.8)
    for i in range(12):
        t = .1 + .4 * i + r.uniform(-.015, .015); a = -2 * (i % 2)
        put(s, R(r, "metal_tin_impacts_deep_*|metal_tin_impacts_wobble_bend_0[34]", -1, .22), t, a - 2, True)
        x = R(r, "water_splash_object_body_*", -3, .3); put(s, resonate(x, 310, 3) + .5 * resonate(x, 890, 4), t + .08, a - 4, True)        # petrol against the wall of the can
    x = k.raw("SW_GasMask")[int(3 * SR): int(9 * SR)]
    for i in range(6): put(s, breath(r, .3, env(.3, (0, 700), (.3, 1300 if i % 2 else 480)), np.hanning(int(.3 * SR)) ** .7, .35, .6), .28 + .8 * i, -9, True); put(s, breath(r, .3, env(.3, (0, 480), (.3, 700)), np.hanning(int(.3 * SR)) ** .7, .4, .6), .68 + .8 * i, -11, True)
    floor(s, r, -40); return s


# ============================================================ WORMS
say("move_worms", "A", "Wet drag", "A heavy wet body is pulled over the ground in long strokes, slurps itself into the earth and rips back out of it.", "mud, leather, wading, flesh hits")
say("move_worms", "C", "Hooked skin", "Hundreds of small hooks grip and let go in waves; below ground they rattle the pebbles.", "gravel, reeds, hollow taps, breaking rock")
say("move_worms", "D", "Deep swimmer", "Something the size of a whale swims through soil: slow pressure, air from blowholes, stones trickling after it.", "breath, deep rumble, rubble, one low call")
say("move_worms", "E", "Lost train", "It moves like a goods train that is no longer one: wheel beats and flange squeal, muffled in its tunnel; it breaks out as a derailment.", "steel wheels, metal scrape, train horn, falling metal")


@snd("move_worms", "A", "slither")
def f(r):
    s = buf(6); w = wave(6, 4, .8)
    x = np.concatenate([R(r, "footstep_mud_walk_*", -6, .6, start=False) for _ in range(14)]); x = k.stretched(x, 1.3, .11, r); x = k.seamless(np.tile(x, 2), 6, .4)
    s += pd.unit(tract(x, 380 + 900 * wave(6, 4, 1, .25), .9, True) * (.18 + w))
    for i in range(4):
        t = .2 + 1.5 * i
        put(s, R(r, "footstep_water_splash_heavy_wading_*", -8, .8, 80, 2500), t + .35, -7, True); put(s, R(r, "footstep_mud_land_*", -7, .6, 50, 1500), t + .1, -6, True)
        put(s, k.glide(R(r, "foley_leather_stretch_couch_chair_01|foley_leather_stretch_couch_chair_1*", -7, .5, 200, 3000, start=False), 0, 3), t + .8, -10, True)
    return s


@snd("move_worms", "A", "under")
def f(r):
    s = buf(6); w = .35 + wave(6, 2, 1)
    put(s, L("S_ParisLiving_Sludge", 6, -2, 4) * w, 0, -3, True)
    b = cloud(r, 6, 5 + 7 * w, lambda g: k.glide(R(g, "bullet_impact_mud_*|footstep_mud_run_*", g.uniform(-10, -4), .3, 90, 2600), 0, g.uniform(2, 7)), w, True); put(s, b, 0, 0, True)
    b = cloud(r, 6, 9 * w, lambda g: pd.blup(g, g.uniform(150, 420), 1), w, True); put(s, b, 0, -8, True)
    put(s, pd.noise(r, len(s), 40, 160) * w, 0, -9, True); return s


@snd("move_worms", "A", "dive")
def f(r):
    s = buf(1.6); put(s, R(r, "footstep_mud_land_*", -4, .8), 0, -3)
    x = np.concatenate([R(r, "footstep_mud_walk_*", -2, .5, start=False) for _ in range(5)]); x = k.glide(k.stretched(x, 1.4, .09, r), 6, -12)[: int(1.25 * SR)]
    x = tract(x, np.geomspace(2200, 260, len(x)), .8) * env(len(x) / SR, (0, .3), (.5, 1), (len(x) / SR, .5)); put(s, x, .06, 0)
    for i in range(7): put(s, R(r, "bullet_impact_mud_*", -3 - 1.2 * i, .3), .12 + .12 * i, -6 - i * .5)
    put(s, R(r, "bullet_impact_body_thump_*", -9, .5), 1.15, -3); put(s, R(r, "footstep_water_splash_heavy_wading_*", -11, .5, 60, 900), 1.14, -6); return s


@snd("move_worms", "A", "emerge")
def f(r):
    s = buf(1.6); put(s, R(r, "footstep_mud_land_*", -8, 1.), 0, 0); put(s, R(r, "S_SmallCaliber_ImpactFlesh_*", -2, .9), 0, -3); put(s, R(r, "bullet_impact_body_flesh_*", -4), .004, -3)
    put(s, pd.tear(r, .5, 260, 400, 3800), .02, -5)
    for t in np.sort(r.uniform(.15, 1.3, 13) ** 1.2): put(s, R(r, "bullet_impact_mud_*|footstep_mud_run_*", r.uniform(-6, 3), .3), t, r.uniform(-17, -8))
    put(s, k.glide(R(r, "footstep_water_splash_heavy_wading_*", -5, .8), 3, -5), .12, -8); return s


@snd("move_worms", "C", "slither")
def f(r):
    s = buf(6); w = wave(6, 4, 1.6)
    s += cloud(r, 6, 20 + 210 * w, lambda g: chitin(g, 700, 2600, .004), .15 + w, True)
    x = grains(np.concatenate([R(r, "footstep_gravel_slide_*", -4, start=False) for _ in range(4)]), r, 6, .1, 55, 1, (-5, 1), True)
    put(s, tract(x, 500 + 1300 * wave(6, 4, 1, .2), .8, True) * (.2 + w), 0, -4, True)
    for i in range(4): put(s, R(r, "bullet_impact_wood_heavy_*", -8, .4), .3 + 1.5 * i, -11, True)
    return s


@snd("move_worms", "C", "under")
def f(r):
    s = buf(6); w = .3 + .7 * wave(6, 3, 1.3)
    put(s, pd.band(cloud(r, 6, 60 * w, lambda g: knock(g, g.uniform(110, 260), .02), w, True), 60, 900), 0, -2, True)      # legs, through soil
    put(s, cloud(r, 6, 26 * w, lambda g: R(g, "bullet_impact_rock_*", g.uniform(1, 9), .07, 300, 5000), w, True), 0, -6, True)     # pebbles jump on top
    put(s, grains(R(r, "footstep_gravel_slide_*", -8), r, 6, .14, 25, 1, (-4, 1), True) * w, 0, -11, True); return s


@snd("move_worms", "C", "dive")
def f(r):
    s = buf(1.6); rate = env(1.4, (0, 30), (.9, 190), (1.4, 60)); b = buf(1.4)
    lay(b, r, random_times(r, rate), lambda g: chitin(g, 900, 3200, .005), env(1.4, (0, .5), (.7, 1), (1.4, .1)))
    x = np.concatenate([R(r, "footstep_gravel_slide_*", -2, .5, start=False) for _ in range(4)])[: int(1.4 * SR)]; x = fit(x, 1.4) * env(1.4, (0, .4), (.6, 1), (1.4, .2))
    put(s, tract(b, np.geomspace(3000, 300, len(b)), 1.), 0, 0); put(s, tract(x, np.geomspace(2600, 220, len(x)), 1.), 0, -1)
    put(s, R(r, "S_KU_Crush_Rock_*", -3, .4), 0, -5); put(s, R(r, "bullet_impact_rock_*", -10, .4), 1.2, -7); put(s, knock(r, 95, .07), 1.2, -6); return s


@snd("move_worms", "C", "emerge")
def f(r):
    s = buf(1.6); put(s, R(r, "S_KU_Crush_Rock_*", -5, .8), 0, 0); put(s, knock(r, 105, .09), 0, -2); put(s, R(r, "bullet_impact_concrete_brick_*", -6), .003, -2)
    b = buf(1.1); lay(b, r, 1.1 * r.uniform(0, 1, 190) ** 1.8, lambda g: chitin(g, 900, 3000, .006), env(1.1, (0, 1), (1.1, .15))); put(s, b, .04, -6)
    rate = env(.8, (0, 40), (.8, 14)); b = buf(.8); lay(b, r, regular(rate), lambda g: knock(g, g.uniform(380, 520), .014), env(.8, (0, 1), (.8, .2))); put(s, b, .55, -7)   # settles its rings
    for t in r.uniform(.15, 1.2, 12): put(s, R(r, "bullet_impact_rock_*", r.uniform(-2, 7), .12), t, r.uniform(-18, -10))
    return s


@snd("move_worms", "D", "slither")
def f(r):
    s = buf(6); w = wave(6, 3, 1.6)
    put(s, pd.noise(r, len(s), 45, 170) * (.06 + w), 0, -4, True); put(s, tract(white(r, 6), 190 + 260 * wave(6, 3, 1, .3), .45, True) * (.05 + w), 0, -2, True)
    for i in range(3): put(s, breath(r, .9, env(.9, (0, 640), (.2, 470), (.9, 260)), env(.9, (0, 0), (.05, 1), (.3, .5), (.9, 0)), .4, .5), 1.35 + 2 * i, -5, True)      # air out of its side
    return space(s, r, .6, .3, 60, 1500, ring=True)


@snd("move_worms", "D", "under")
def f(r):
    s = buf(6); w = .07 + wave(6, 2, 2.2)
    put(s, purr(r, 6, 11 + 5 * wave(6, 2), w, 95, 1000, .03, True), 0, -1, True); put(s, pd.noise(r, len(s), 40, 130) * w, 0, -7, True)
    put(s, L("S_BerlinSpot_RubbleTrickle", 6, -6, 9, 250, 3500) * (.3 + w), 0, -11, True); return space(s, r, .9, .35, 50, 1200, ring=True)


@snd("move_worms", "D", "dive")
def f(r):
    s = buf(1.6); put(s, breath(r, .7, env(.7, (0, 500), (.7, 1100)), env(.7, (0, .2), (.5, 1), (.7, 0)), .5, .5), 0, -5)                                              # breathes in, goes under
    x = whale(1.1, [(0, 190), (.3, 150), (1.1, 52)], r, 7, .6, .5) * env(1.1, (0, 0), (.15, 1), (1.1, .1)); put(s, x, .42, -2)
    y = pd.band(k.raw("cinematic_deep_low_whoosh_impact_03"), 40, 1500); put(s, y[: int(1.1 * SR)], .45, -4)
    put(s, tract(white(r, 1.1), np.geomspace(900, 130, int(1.1 * SR)), .6) * env(1.1, (0, 0), (.15, 1), (1.1, 0)), .5, -7); return space(s, r, .5, .25, 60, 1200)


@snd("move_worms", "D", "emerge")
def f(r):
    s = buf(1.6); put(s, on(k.raw("explosion_deep_low_1"))[: int(1.5 * SR)], 0, 0); put(s, on(k.raw("cinematic_deep_boom_impact_01"))[: int(1.4 * SR)], 0, -4); put(s, R(r, "MediumCaliber_StoneImpact_*", -3, 1.2, 100), 0, -5)
    put(s, breath(r, 1.1, env(1.1, (0, 1500), (.15, 900), (1.1, 300)), env(1.1, (0, 0), (.03, 1), (.35, .45), (1.1, 0)), .6, .7), .1, -2)                              # the blowhole
    put(s, whale(1., [(0, 70), (.2, 165), (1, 88)], r, 8, .7, .6) * np.hanning(int(SR)), .3, -7); return space(s, r, .6, .25, 60, 2000)


def beats(s, r, t, db, semi, hi):
    for j, d in enumerate((0, .16, .52, .68)): put(s, R(r, "metal_drum_impact_thud_*", semi, .25, 60, hi), t + d, db - 2 * (j % 2), True); put(s, R(r, "metal_tin_impacts_deep_*", semi + 1, .2, 90, hi), t + d, db - 6, True)


@snd("move_worms", "E", "slither")
def f(r):
    s = buf(6)
    for i in range(4): beats(s, r, .15 + 1.5 * i, 0, -2, 4000)
    x = np.concatenate([R(r, "metal_scrape_deep_grind_squeak_*", -3, start=False) for _ in range(8)]); put(s, k.seamless(x, 6, .5) * (.4 + .6 * wave(6, 4)), 0, -7, True)
    put(s, L("metal_low_creaking_ship_structure_loop", 6, 3, 0, 90, 2500), 0, -10, True); return s


@snd("move_worms", "E", "under")
def f(r):
    s = buf(6)
    for i in range(6): beats(s, r, .1 + i, -1, -7, 620)
    put(s, L("S_Medium_Tank_Driving_Slow", 6, -6, 15, 35, 420), 0, -5, True); x = L("metal_low_creaking_ship_structure_loop", 6, -2, 1, 150, 800); put(s, x, 0, -10, True)
    put(s, L("S_BerlinSpot_RubbleTrickle", 6, -3, 3, 400, 4000), 0, -15, True); return space(s, r, .5, .35, 60, 700, ring=True)


@snd("move_worms", "E", "dive")
def f(r):
    s = buf(1.6); h = k.glide(k.stretched(k.raw("train_horn_01"), 1.5, .08, r), -5, -15); h = fit(h, 1.4) * env(1.4, (0, .3), (.15, 1), (1.4, .1)); put(s, tract(h, np.geomspace(1500, 230, len(h)), .9), 0, -2)
    t = 0; gap = .2
    while t < 1.3: put(s, pd.band(R(r, "metal_drum_impact_thud_*", -4, .3), 50, 4000 * np.exp(-1.6 * t)), t, -3); t += gap; gap *= .88
    x = tract(k.seconds(R(r, "metal_scrape_deep_grind_squeak_*", -2, start=False), 1.4, r), np.geomspace(2200, 250, int(1.4 * SR)), .9); put(s, x, 0, -6); put(s, R(r, "metal_drum_impact_thud_*", -10, .4), 1.3, -6); return s


@snd("move_worms", "E", "emerge")
def f(r):
    s = buf(1.6); put(s, R(r, "HeavyMetalObj_Collapse_*", -2, 1.5), 0, -1); put(s, R(r, "metal_sheet_impacts_*", -7, .8), 0, -1); put(s, R(r, "MediumCaliber_StoneImpact_Punch_*", 0, 1.2), 0, -3); put(s, R(r, "MetalDebrisCollapse_*", -5, 1.4, 150, 5000), .06, -7)
    h = k.glide(k.raw("train_horn_02"), -9, -2); put(s, talk(fit(R(r, "RunOverScream_Male_*", -4, 1.), 1.), fit(np.tile(h, 3), 1.)), .22, -5); return s
