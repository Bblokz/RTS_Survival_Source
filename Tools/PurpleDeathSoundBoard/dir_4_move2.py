"""Second round of some sounds of move_legs and move_worms: these replace the first ones."""
from dir_4_move import *


@snd("move_legs", "A", "crawler")
def f(r):
    s = buf(6); H = pack(r, 6, 6, (7, 10), 2, .05)
    play(s, r, H, lambda g: k.glide(R(g, M, g.uniform(-5, 0), .13, 130, 1500), g.uniform(-5, 0), g.uniform(0, 5))); s = pd.unit(s)
    b = buf(6); play(b, r, [((t + .1) % 6, g) for t, g in H[::2]], lambda g: k.glide(R(g, "bullet_impact_mud_*", 0, .08, 200, 1900), -4, 7)); s += .55 * pd.unit(b)      # the point comes out again
    floor(s, r, -44); return s


@snd("move_legs", "B", "crawler")
def f(r):
    s = buf(6); H = pack(r, 6, 6, (6, 9), 2, 0)
    play(s, r, H, lambda g: ring_modes(np.exp(g.uniform(np.log(950), np.log(2300))), .3, g, .045, (1, 2.32), .4), True, 90); s = pd.unit(s)
    b = buf(6); play(b, r, H[::3], ding(420, 700, .02)); s += .5 * pd.unit(b)
    s = space(s, r, .15, .1, 300, 4000, ring=True); floor(s, r, -46); return s


@snd("move_legs", "C", "crawler")
def f(r):
    s = buf(6); go = np.clip(.45 + 1.6 * smooth(r, 6 * SR, .35, 1.1), .13, 1)                      # the whole pack darts and listens
    H = [(t, g * go[min(int(t * SR), 6 * SR - 1)]) for t, g in pack(r, 6, 6, (14, 20), 3, .6)]; H = [h for h in H if h[1] > .1]
    play(s, r, H, lambda g: knock(g, g.uniform(520, 1300), .007)); s = pd.unit(s)
    x = grains(R(r, "S_KU_Crush_Reeds_*", -3), r, 6, .06, 60, 1, (-4, 2), True) * go; s += .3 * pd.unit(x)
    floor(s, r, -44, 300, 4000); return s


@snd("move_legs", "E", "crawler")
def f(r):
    s = buf(6); H = pack(r, 6, 6, (5, 8), 1, 0)
    play(s, r, H, lambda g: R(g, "metal_tin_impacts_soft_*", g.uniform(-1, 5), .2, 250, 5000)); s = pd.unit(s)
    b = buf(6); play(b, r, [((t + .03) % 6, g) for t, g in H], lambda g: ring_modes(g.uniform(700, 1500), .3, g, .05, (1, 2.76), .4, .012), True, 90); s += 1.1 * pd.unit(b)       # mess tins and spoons
    b = buf(6); play(b, r, H[1::2], lambda g: R(g, "footstep_concrete_slide_01|footstep_concrete_slide_02", 0, .08)); s += .5 * pd.unit(b)
    floor(s, r, -46); return s


@snd("move_legs", "B", "ram")
def f(r):
    s = buf(6)
    for i in range(5):
        t = .2 + 1.2 * i
        for j in range(5): put(s, ring_modes(r.uniform(190, 330) * 1.13 ** j, .8, r, .13, (1, 1.58, 2.24, 3.4), .6), t + .075 * j + r.uniform(0, .02), -1.6 * j, True)
        put(s, R(r, "metal_drum_impact_thud_*", -7, .5, 40, 900), t, -6, True); put(s, R(r, "S_KU_Crush_Rock_*", -5, .3), t + .02, -12, True)
        n = int(.5 * SR); put(s, bowed(np.linspace(150, 122, n), .5, r, (1, 1.58, 2.24, 3.4), .9) * np.hanning(n), t + .55, -8, True)                                # plate rubs over plate
    floor(s, r, -42, 80, 900); return s


@snd("move_legs", "C", "ram")
def f(r):
    s = buf(6); w = np.clip(wave(6, 9, 1.) * 1.3 - .3, 0, 1)
    s += cloud(r, 6, 170 * w, lambda g: knock(g, g.uniform(480, 1200), .008), w, True)
    put(s, cloud(r, 6, 90 * w, lambda g: chitin(g, 1400, 3200, .004), w, True), 0, -8, True)
    put(s, grains(R(r, "footstep_gravel_slide_*", 0, None, 500, 5000), r, 6, .07, 50, 1, (-3, 2), True) * w, 0, -10, True)
    for i in range(9): put(s, R(r, "bullet_impact_wood_heavy_*", -8, .25), (i + .5) / 9 * 6, -9, True)
    floor(s, r, -42); return s


@snd("move_legs", "E", "ram")
def f(r):
    s = buf(6); w = wave(6, 6, .8, -.06)
    put(s, pd.band(L("S_Medium_Tank_Driving_Slow", 6, 0, 9), 160, 5000, 2) * (.25 + w), 0, -7, True)
    for i in range(6):
        t = .15 + i
        put(s, R(r, "metal_drum_impact_thud_*", -4, .5, 70), t, -2 - 1.5 * (i % 2), True); put(s, R(r, "metal_sheet_impacts_*", -5, .6, 150, 4500), t + .02, 0, True)
        put(s, k.fade(R(r, "metal_low_creak_squeak_*|door_A_creak_0*", 0, .45, 250, 3500, start=False), .1, .15), t + .45, -5, True)
    return s


@snd("move_legs", "B", "walker")
def f(r):
    s = buf(6); F = (208, 251, 229, 283, 217, 266, 240, 296)
    for i in range(8):
        b = buf(.7); put(b, ring_modes(F[i], .5, r, .075, (1, 1.71, 2.64, 4.1), .6), 0, 0); put(b, R(r, "footstep_ice_crunchy_land_*", -2, .15), 0, -5); put(b, shards(r, .5, 22, 1500, 4200, 1.2, .04), .09, -5)
        put(s, b, .12 + .75 * i, (0, -1, -.5, -1.5)[i % 4], True)
    s = space(s, r, .2, .1, 200, 2500, ring=True); floor(s, r, -42); return s


@snd("move_legs", "C", "walker")
def f(r):
    s = buf(6)
    for i in range(8):
        t = .12 + .75 * i; a = (0, -2, -1, -3)[i % 4]
        put(s, knock(r, r.uniform(240, 430), .025), t, a - 2, True); put(s, chitin(r, 1200, 2200, .008), t + .004, a - 6, True)
        b = buf(.5); lay(b, r, regular(env(.5, (0, 52), (.5, 15))), lambda q: pd.band(chitin(q, 900, 2300, .012), 600, 5000), env(.5, (0, .2), (.07, 1), (.25, .5), (.5, .08)))
        put(s, b, t + .06, a, True)
    floor(s, r, -44); return s


@snd("move_legs", "E", "walker")
def f(r):
    s = buf(6)
    for i in range(8):
        t = .12 + .75 * i; a = (0, -2, -1, -3)[i % 4]
        put(s, R(r, "metal_tin_impacts_deep_*", -5, .3), t, a - 1, True); put(s, R(r, "footstep_concrete_slide_01|footstep_concrete_slide_04", -5, .12), t, a - 7, True)
        x = R(r, "door_old_wooden_squeak_*", (-4, -1, -6, -3)[i % 4], .42, 250, 3500, start=False); put(s, k.fade(x, .06, .08), t + .26, a + 2, True)
    floor(s, r, -44); return s


@snd("move_legs", "C", "burster")
def f(r):
    s = buf(4.8)
    for i in range(12):
        t = .1 + .4 * i + r.uniform(-.012, .012); a = -2 * (i % 2)
        b = buf(.2); lay(b, r, .17 * r.uniform(0, 1, 45) ** 1.4, lambda q: chitin(q, 1300, 3000, .004)); put(s, pd.band(b, 700, 6000), t + .05, a, True)                   # dry seeds fall to the front of the bag
        for j in range(3): put(s, knock(r, r.uniform(330, 420), .014), t + .06 * j - .02, a - 3 - 2 * j, True)
    floor(s, r, -44, 300, 3000); return s


@snd("move_legs", "E", "burster")
def f(r):
    s = buf(4.8)
    for i in range(12):
        t = .1 + .4 * i + r.uniform(-.015, .015); a = -2 * (i % 2)
        put(s, R(r, "metal_tin_impacts_deep_*|metal_tin_impacts_wobble_bend_0[34]", 1, .25), t, a, True)
        x = R(r, "water_splash_object_body_*", -1, .22); put(s, resonate(x, 330, 12) + .5 * resonate(x, 905, 14), t + .1, a - 8, True)
    for i in range(6):
        for at, c in ((.3, (800, 1500)), (.7, (560, 430))): put(s, breath(r, .32, env(.32, (0, c[0]), (.32, c[1])), np.hanning(int(.32 * SR)) ** .7, .3, .6), at + .8 * i, -8, True)
    floor(s, r, -42); return s


# ---------------- worms
@snd("move_worms", "C", "slither")
def f(r):
    s = buf(6); w = np.clip(1.4 * wave(6, 5, 1.2) - .25, 0, 1)
    s += cloud(r, 6, 260 * w, lambda g: chitin(g, 900, 3200, .0035), w, True)
    x = grains(np.concatenate([R(r, "S_KU_Crush_Reeds_*", -2, start=False) for _ in range(3)]), r, 6, .06, 70, 1, (-5, 1), True); put(s, x * w, 0, -5, True)
    for i in range(5): put(s, knock(r, r.uniform(240, 330), .03), (i + .16) * 1.2, -9, True)                                                                                # rings of the body close
    floor(s, r, -42, 200, 3000); return s


@snd("move_worms", "E", "slither")
def f(r):
    s = buf(6)
    for i in range(4): beats(s, r, .15 + 1.5 * i, 0, 6, 6000)
    x = np.concatenate([R(r, "metal_scrape_deep_grind_squeak_*", 0, start=False) for _ in range(9)]); put(s, pd.band(k.seamless(x, 6, .4), 350, 3200) * (.15 + .85 * wave(6, 4)), 0, 0, True)
    put(s, L("chair_frame_metal_creak_squeak_loop", 6, -3, 0, 300, 3000), 0, -8, True); return pd.band(s, 110, 9000, 2)


@snd("move_worms", "E", "under")
def f(r):
    s = buf(6)
    for i in range(4): beats(s, r, .15 + 1.5 * i, 0, 0, 1500)
    put(s, L("metal_low_creaking_ship_structure_loop", 6, 7, 1, 350, 1800), 0, -10, True); put(s, L("S_Medium_Tank_Driving_Slow", 6, 0, 15, 90, 700), 0, -14, True)
    return space(s, r, .35, .2, 150, 1500, ring=True)


@snd("move_worms", "C", "dive")
def f(r):
    s = buf(1.6); put(s, R(r, "S_KU_Crush_Rock_*", 1, .12), 0, -6)
    T = regular(env(1.15, (0, 9), (.6, 22), (1.15, 48))); b = buf(1.25)                                    # ring after ring goes down the hole, faster and deeper
    for t, f in zip(T, np.geomspace(1500, 330, len(T))): pd.add(b, knock(r, f * r.uniform(.72, 1.38), .012) * r.uniform(.6, 1), t, False)
    put(s, b, .02, 0); put(s, cloud(r, 1.15, 70, lambda g: chitin(g, 1200, 3200, .004)) * env(1.15, (0, .5), (.8, 1), (1.15, .2)), .02, -12)
    put(s, knock(r, 150, .05), 1.24, -2); put(s, R(r, "bullet_impact_rock_*", -8, .15), 1.24, -6); return s


@snd("move_worms", "A", "emerge")
def f(r):
    s = buf(1.6); put(s, R(r, "footstep_mud_land_*", -8, .5), 0, 0); put(s, R(r, "bullet_impact_body_flesh_*", -5), .003, -2); put(s, pd.tear(r, .42, 240, 500, 3800), .02, -5)
    put(s, k.glide(R(r, "footstep_water_splash_heavy_wading_*", -3, .6), 4, -6), .1, -5)
    for t in np.sort(r.uniform(.45, 1.35, 9)): put(s, R(r, "bullet_impact_mud_*|footstep_mud_run_*", r.uniform(-5, 2), .2), t, r.uniform(-14, -7))                             # clods come down
    return s


@snd("move_worms", "C", "emerge")
def f(r):
    s = buf(1.6); put(s, R(r, "S_KU_Crush_Rock_*", 0, .16), 0, 1); put(s, knock(r, 240, .035), 0, 1)
    T = .2 + regular(env(1.25, (0, 7), (.6, 17), (1.25, 48)))                                     # the rings snap open one by one, faster and faster, and end in a rattle
    for i, t in enumerate(T): q = i / len(T); put(s, knock(r, r.uniform(520, 1050) * (1 + .7 * q), .011), t, -10 + 9 * q); put(s, chitin(r, 1400, 3000, .006), t, -15 + 9 * q)
    return s


@snd("move_worms", "D", "emerge")
def f(r):
    s = buf(1.6); put(s, pd.band(on(k.raw("cinematic_deep_boom_impact_01")), 40, 900)[: int(.9 * SR)] * np.exp(-tt(.9) / .16), 0, 0); put(s, pd.close(r, 150, 60, .12, 1.), 0, -2)
    g = env(1.3, (0, 0), (.06, 1), (.3, .75), (1.3, 0)); put(s, breath(r, 1.3, env(1.3, (0, 420), (.12, 1250), (1.3, 480)), g, .35, .7), .28, -3)                                   # then the blowhole
    put(s, whale(1.1, [(0, 88), (.25, 205), (1.1, 120)], r, 8, .7, .5) * np.hanning(int(1.1 * SR)), .32, -6); return space(s, r, .4, .15, 60, 2000)


@snd("move_worms", "E", "emerge")
def f(r):
    s = buf(1.6); put(s, R(r, "metal_drum_impact_thud_*", -3, .35), 0, 0); put(s, R(r, "metal_sheet_impacts_*", -3, .3), 0, 0); put(s, R(r, "bullet_impact_concrete_brick_*", -5), 0, -1)
    h = k.stretched(k.raw("train_horn_01"), 1.3, .08, r); h = fit(k.glide(h, -10, 3), .95) * env(.95, (0, 0), (.15, .12), (.85, 1), (.95, .9)) ** 1.3; put(s, crush(pd.unit(h), 2.5) * (1 + .5 * smooth(r, len(h), 20, 50)), .14, 0)      # the horn climbs towards you
    put(s, R(r, "metal_sheet_impacts_*", -5, .5), 1.08, 1); put(s, R(r, "metal_drum_impact_thud_*", -5, .5), 1.08, 0); put(s, R(r, "metal_tin_impacts_wobble_bend_*", -3, .3), 1.24, -6); return s                                  # and the wagon crashes down