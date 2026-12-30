"""Rows replies, hurt."""
from dir_4_core import *

# ============================================================ REPLIES
say("replies", "B", "Rubbed glass", "A wet finger on a glass body: small ones squeak a question or tap an answer, large ones groan like a bowl under pressure.", "rubbed and struck glass, pouring beads")
say("replies", "C", "Chirrs and jaws", "Short scraped chirrs that ask or insist; large ones clack their jaws and shake their quills.", "scraped file, hollow knocks, dry rattle")
say("replies", "D", "Calls", "Tiny to huge, one kind of animal: the small one calls like a calf, the large one moans, and roars when it is sent to attack.", "gliding whale calls, breath, purr")
say("replies", "E", "Stolen voices", "It answers with voices that are not its own: a dog bent into a question, a swan slowed to a groan, a man's scream inside a train horn.", "dog, swan, goat, train horn, screams, lost radio")


def rub(r, s, pts, partials=(1, 2.32, 4.25), rough=.6):
    f = np.exp(np.interp(tt(s), [p[0] for p in pts], np.log([p[1] for p in pts]))); g = np.interp(tt(s), [p[0] for p in pts], [p[2] for p in pts])
    x = bowed(f, s, r, partials, rough); x = x * np.clip(.65 + .6 * osc(.09 * f), .1, 1.3)                   # stick and slip
    squeal = tract(white(r, s), f * 2.32, .16) * (.6 + .5 * smooth(r, len(f), 40, 160))                  # the finger itself
    return pd.unit(pd.unit(x) * g + .55 * squeal * g)


@snd("replies", "B", "small_sel")
def f(r):
    s = buf(.6); put(s, glass(r, 900, 1000, .02), 0, -8); put(s, rub(r, .42, [(0, 560, 0), (.05, 600, .8), (.18, 640, .5), (.3, 900, 1), (.42, 1050, 0)]), .03, 0); return space(s, r, .12, .12, 300, 4000)


@snd("replies", "B", "small_go")
def f(r):
    s = buf(.7)
    for t, f, a in ((0, 720, -3), (.095, 960, -2), (.18, 1280, 0)): put(s, ring_modes(f, .35, r, .05, (1, 2.32, 4.25), .5), t, a); put(s, glass(r, .5 * f, .55 * f, .02), t, a - 5)
    put(s, rub(r, .3, [(0, 900, 0), (.04, 980, 1), (.2, 760, .7), (.3, 620, 0)]), .25, -4); return space(s, r, .12, .12, 300, 4000)


@snd("replies", "B", "big_sel")
def f(r):
    s = buf(.9); put(s, ring_modes(148, .9, r, .16, (1, 1.58, 2.24, 3.4, 4.9), .75), 0, -3)
    put(s, rub(r, .75, [(0, 122, 0), (.12, 128, 1), (.4, 141, .8), (.75, 118, 0)], (1, 1.58, 2.24, 3.4, 4.9, 7.1), 1.), .06, 0); return space(s, r, .25, .15, 120, 2500)


@snd("replies", "B", "big_go")
def f(r):
    s = buf(1.1)
    for t in (0, .1): put(s, glass(r, 330, 420, .04), t, 0); put(s, R(r, "footstep_ice_crunchy_land_*", 3, .08), t, -2)
    put(s, rub(r, .72, [(0, 160, .2), (.4, 190, .8), (.7, 262, 1), (.72, 270, .8)], (1, 1.58, 2.24, 3.4, 4.9, 7.1), 1.), 0, -2)
    put(s, R(r, "footstep_ice_crunchy_land_*", -5, .35), .7, 0); put(s, ring_modes(176, .4, r, .1, (1, 1.58, 2.24, 3.4, 4.9), .75), .7, 1); put(s, shards(r, .35, 26, 1300, 4500, 2, .025), .71, -7); return s


@snd("replies", "B", "cloud_sel")
def f(r):
    s = buf(.8); g = env(.7, (0, .3), (.18, 1), (.4, .5), (.7, 0)); put(s, tract(cloud(r, .7, 420 * g, ding(1000, 3400, .009), g, False, 40), np.linspace(1100, 3000, int(.7 * SR)), .8), 0, 0)
    for t, f in ((.02, 420), (.14, 510), (.23, 640)): put(s, glass(r, f, f * 1.05, .04), t, -4)
    return s


def chirr(r, s, teeth0, teeth1, res, g=None, q=9):
    x = stridulate(r, s, np.linspace(teeth0, teeth1, int(round(s * SR))), res, q); return x * (np.hanning(len(x)) ** .5 if g is None else g)


@snd("replies", "C", "small_sel")
def f(r):
    s = buf(.6); put(s, chirr(r, .13, 85, 95, (900, 1500, 2600)), 0, -3); put(s, chirr(r, .24, 90, 150, (1000, 1750, 2900)), .2, 0); put(s, knock(r, 700, .01), .46, -6); return space(s, r, .06, .15, 300, 4000)


@snd("replies", "C", "small_go")
def f(r):
    s = buf(.7)
    for i, t in enumerate((0, .07, .14)): put(s, knock(r, 480 + 160 * i, .02), t, -1); put(s, chirr(r, .05, 170, 150, (1500, 2400, 3500)), t + .015, -5)
    T = regular(env(.36, (0, 26), (.36, 44))); b = buf(.36)
    for t in T: pd.add(b, knock(r, r.uniform(620, 1300), .009) * (1 - 1.8 * t), t, False)
    put(s, b, .28, 0); return space(s, r, .06, .12, 300, 4000)


@snd("replies", "C", "big_sel")
def f(r):
    s = buf(.9)
    for t, a in ((0, 0), (.17, -3)): put(s, knock(r, r.uniform(205, 230), .05), t, a); put(s, R(r, "bullet_impact_wood_light_*", -4, .2), t, a - 3); put(s, chitin(r, 800, 1200, .012), t, a - 8)
    b = buf(.6); lay(b, r, regular(env(.6, (0, 30), (.25, 38), (.6, 14))), lambda g: knock(g, g.uniform(420, 900), .01), env(.6, (0, .1), (.2, 1), (.6, .15))); put(s, b, .27, -4); return space(s, r, .1, .15, 150, 2500)


@snd("replies", "C", "big_go")
def f(r):
    s = buf(1.1); g = env(.8, (0, .15), (.7, 1), (.8, .7)); b = buf(.8); lay(b, r, regular(env(.8, (0, 16), (.8, 75))), lambda q: knock(q, q.uniform(380, 1100), .009), g); put(s, b, 0, -2)
    put(s, chirr(r, .55, 28, 60, (420, 780, 1500), np.linspace(0, 1, int(.55 * SR)) ** 1.5, 4), .25, -4)
    put(s, knock(r, 165, .06), .82, 1); put(s, R(r, "bullet_impact_wood_heavy_*", -1, .25), .82, 0); put(s, R(r, "S_KU_Crush_Stump_*", 0, .2), .82, -3); return s


@snd("replies", "C", "cloud_sel")
def f(r):
    s = buf(.8); w = env(.72, (0, .2), (.12, 1), (.25, .25), (.42, .9), (.72, 0)); b = buf(.72); lay(b, r, random_times(r, 190 * w), lambda g: knock(g, g.uniform(450, 1800), .005), w); put(s, b, 0, 0)
    put(s, R(r, "S_KU_Crush_Reeds_*", -8, .7, 200, 3000)[: 33600] * w[: 33600], 0, -7); return s


@snd("replies", "D", "small_sel")
def f(r):
    s = buf(.6); put(s, whale(.4, [(0, 215), (.12, 195), (.4, 410)], r, 6, .5, .25) * env(.4, (0, 0), (.04, 1), (.3, .8), (.4, 0)), 0, 0); put(s, breath(r, .25, 900, np.hanning(int(.25 * SR))), .3, -11); return space(s, r, .3, .3, 150, 2500)


@snd("replies", "D", "small_go")
def f(r):
    s = buf(.7)
    for t, a, b, d in ((0, 520, 330, .13), (.17, 560, 250, .32)): put(s, whale(d, [(0, a), (.35 * d, max(a, b) * 1.15), (d, b)], r, 7, .6, .4) * env(d, (0, 0), (.02, 1), (.7 * d, .8), (d, 0)), t, 0)
    return space(s, r, .3, .28, 150, 2500)


@snd("replies", "D", "big_sel")
def f(r):
    s = buf(.9); x = whale(.8, [(0, 84), (.3, 112), (.8, 74)], r, 10, .75, .5); put(s, x * env(.8, (0, 0), (.08, 1), (.5, .8), (.8, 0)), 0, 0); put(s, breath(r, .5, np.linspace(520, 320, int(.5 * SR)), np.hanning(int(.5 * SR))), .35, -9); return space(s, r, .5, .3, 70, 1500)


@snd("replies", "D", "big_go")
def f(r):
    s = buf(1.1); n = int(.95 * SR); x = throat(np.exp(np.interp(tt(.95), (0, .12, .95), np.log((70, 128, 52)))), .95, r, ((420, 900, 2000), (640, 1150, 2300), (380, 760, 1700)), .9, .5)
    put(s, x * env(.95, (0, 0), (.05, 1), (.6, .8), (.95, 0)), 0, 0); put(s, purr(r, .95, np.linspace(42, 19, n), env(.95, (0, 1), (.95, .3)), 120, 1400, .012), .02, -2); return space(s, r, .5, .22, 80, 1800)


@snd("replies", "D", "cloud_sel")
def f(r):
    s = buf(.8); n = int(.42 * SR); put(s, breath(r, .42, np.geomspace(420, 1250, n), env(.42, (0, 0), (.06, .5), (.36, 1), (.42, 0)), .4, .5), 0, 0); put(s, purr(r, .4, 24, env(.4, (0, 1), (.4, 0)), 140, 1200), .38, 0); return s


@snd("replies", "E", "small_sel")
def f(r):
    x = k.glide(R(r, "dog_bark_small_0[13567]", 0, .3), -5, 6); s = buf(.6); put(s, tract(x, np.geomspace(600, 1900, len(x)), .9), 0, 0); put(s, tract(k.glide(R(r, "goat_call_0[23]", 5, .22), -3, 5), 1300, .8), .2, -4); return s


@snd("replies", "E", "small_go")
def f(r):
    s = buf(.7); x = crush(R(r, "dog_bark_small_0[13567]", 6, .1), 3); put(s, k.glide(x, 4, -6), 0, 0); put(s, k.glide(x, 6, -4), .12, 0); put(s, R(r, "metal_tin_impacts_soft_*", 3, .06), 0, -4); y = R(r, "dog_bark_small_0[24]", -1, .32); put(s, k.glide(crush(y, 2.5), 4, -5), .3, 0); return s


@snd("replies", "E", "big_sel")
def f(r):
    s = buf(.9); x = k.glide(R(r, "bird_black_swan_honk_call_0[1345]", -15, .85, start=False), -1, 2); put(s, fit(x, .85) * env(.85, (0, .2), (.12, 1), (.6, .9), (.85, 0)), 0, 0); put(s, k.fade(R(r, "metal_low_creak_squeak_*", -7, .7, 80, 2200), .05, .3), .1, -8); return s


@snd("replies", "E", "big_go")
def f(r):
    s = buf(1.1); h = k.glide(k.stretched(k.raw("train_horn_01"), 1.2, .08, r), -7, -12); h = fit(h, 1.02); v = fit(R(r, "RunOverScream_Male_0[1457]", -7, 1.02), 1.02)
    e = env(1.02, (0, .3), (.06, 1), (.75, .9), (1.02, 0)); put(s, crush(h, 3) * e, 0, -2); put(s, talk(v, h + .15 * white(r, 1.02), 24, 120, 6000) * e, 0, 0); put(s, R(r, "metal_sheet_impacts_*", -8, .7), 0, -6); return s


@snd("replies", "E", "cloud_sel")
def f(r):
    s = buf(.8); w = whisper(r, .7, 3, (7, 11), 1., False)[::-1]; put(s, w * env(.7, (0, .6), (.3, 1), (.7, 0)), .03, 0); put(s, radio(pd.noise(r, int(.05 * SR), 300, 4000)), 0, -4)
    n = int(.62 * SR); put(s, radio(whale(.62, [(0, 700), (.2, 480), (.62, 900)], r, 3) * np.hanning(n)), .02, -11); return s


# ============================================================ HURT
say("hurt", "A", "Meat", "A slap into wet flesh and a rib that cracks; on armour the shot slides off a thick hide. Fire makes fat hiss and spit.", "flesh hits, bones, leather, wood, burning")
say("hurt", "B", "Cracked vessel", "Glass ticks, cracks and leaks. On black glass the shot rings once, hard and clean, and the splinter sings away. In fire the beads burst.", "struck thick glass, cracking ice, splinters, a passing bullet")
say("hurt", "C", "Broken shell", "A shell cracks and the legs scrabble; the armour answers with a dry clack and the bullet rolls off. Fire makes the husks pop.", "splitting wood, hollow knocks, scraped shriek, popping")
say("hurt", "E", "Borrowed pain", "It yelps like the dog it ate and howls like steel; armour gives the ricochet of a tank, and the burning swarm screams with many voices.", "dog, swan, steel hits, ricochet, screams, burning bus")


@snd("hurt", "A", "small")
def f(r):
    s = buf(.4); put(s, R(r, "S_SmallArms_Impact_Flesh*", 1, .35), 0, 0); put(s, R(r, "bullet_impact_body_flesh_*", 4, .2), 0, -3); put(s, k.glide(R(r, "foley_leather_stretch_couch_chair_*", 9, .22, 500, 5000), 5, -5), .06, -7); put(s, R(r, "footstep_mud_walk_*", 3, .2), .14, -11); return s


@snd("hurt", "A", "plate")
def f(r):
    s = buf(.7); put(s, R(r, "bullet_impact_wood_heavy_*", 2, .25), 0, 0); put(s, knock(r, 270, .03), 0, -2); put(s, R(r, "bullet_impact_body_thump_*", -2, .3), .003, -5)
    x = tract(white(r, .5), np.geomspace(2000, 500, int(.5 * SR)), .8) * env(.5, (0, 0), (.06, 1), (.5, 0)) ** 1.3; put(s, x, .05, -8)                                      # slides off and is gone
    put(s, k.fade(R(r, "foley_leather_stretch_couch_chair_*", -5, .3, 120, 2500), .04, .1), .3, -10); return s


@snd("hurt", "A", "big")
def f(r):
    s = buf(1.); put(s, R(r, "S_SmallCaliber_ImpactFlesh_*", 0, .8, 60), 0, 0); put(s, R(r, "bullet_impact_body_flesh_*", -5), 0, 0); put(s, R(r, "bone_break_neck_snap_crack_0[24]", -6, .25, 200, 5000), .03, -3); put(s, R(r, "footstep_mud_land_*", -5, .6), .02, -5)
    n = int(.65 * SR); put(s, breath(r, .65, np.geomspace(820, 300, n), env(.65, (0, 0), (.08, 1), (.65, 0)), .4, 1.), .2, -5); return s


@snd("hurt", "A", "burning")
def f(r):
    s = buf(4); w = surge(r, 4, .15, 1, (.6, 2.2)); n = 4 * SR
    put(s, tract(white(r, 4), 2300 + 1300 * w, .5, True) * w * np.clip(.6 + .6 * smooth(r, n, 20, 90), 0, 1), 0, 0, True)                      # fat hisses
    put(s, cloud(r, 4, 13, lambda g: k.glide(R(g, "bullet_impact_mud_*|footstep_mud_run_*", -4, .2, 100, 1600), 0, 8), None, True), 0, -1, True)       # and boils
    put(s, L("S_BerlinSpot_BusFire", 4, -8, 5, 60, 900), 0, -9, True); return s


def surge(rng, s, lo=.35, hi=1., speed=(.4, 1.6)): return lo + (hi - lo) * np.clip(.5 + .62 * smooth(rng, int(round(s * SR)), *speed), 0, 1)


@snd("hurt", "B", "small")
def f(r):
    s = buf(.4); put(s, ring_modes(940, .38, r, .07, (1, 2.32, 4.25), .55), 0, 0); put(s, R(r, "footstep_ice_crunchy_land_*", 8, .05, 500), 0, -5)
    for t in np.cumsum(r.uniform(.012, .05, 7)): put(s, ring_modes(r.uniform(1300, 3000), .15, r, .03), t, r.uniform(-14, -6))
    return s


@snd("hurt", "B", "plate")
def f(r):
    s = buf(.7); put(s, ring_modes(412, .7, r, .15, (1, 1.58, 2.24, 3.4, 4.9, 6.6), .85, .003), 0, 0); put(s, R(r, "bullet_impact_rock_*", 0, .12), 0, 0)
    x = R(r, "bullet_flyby_slow_0[12]", -1, .5, 500, 5000, start=False); put(s, k.fade(k.glide(x, 4, -5), .03, .2), .03, -8)                    # the splinter sings away
    put(s, ring_modes(1730, .4, r, .06, (1, 1.83, 2.71), .5), .004, -8); return s


@snd("hurt", "B", "big")
def f(r):
    s = buf(1.); put(s, ring_modes(236, .9, r, .16, (1, 1.58, 2.24, 3.4, 4.9), .8), 0, 0); put(s, R(r, "footstep_ice_crunchy_land_0[1346]", -1, .15), 0, -2)
    for t in (.09, .2, .26, .38): put(s, R(r, "footstep_ice_crunchy_land_*", 5, .05, 500, 7000), t, -5 - 6 * t); put(s, ring_modes(r.uniform(700, 1500), .25, r, .04), t, -8 - 6 * t)     # the crack runs on
    for t, f in ((.44, 330), (.56, 285), (.71, 250)): n = int(.09 * SR); q = np.arange(n) / n; put(s, (osc(f * (1 + .6 * q)) + .4 * tract(r.normal(0, 1, n), 2.5 * f, .4)) * np.sin(np.pi * q) ** .8, t, -6)     # it leaks
    return s


@snd("hurt", "B", "burning")
def f(r):
    s = buf(4); w = surge(r, 4)
    for t in random_times(r, 13 * w): f = r.uniform(700, 2200); put(s, glass(r, f, f * 1.1, .012), t, r.uniform(-9, 0), True); put(s, shards(r, .16, 7, 1.6 * f, 3.5 * f, 1.5, .012), t + .004, r.uniform(-15, -7), True)
    put(s, cloud(r, 4, 60 * w, ding(1200, 3400, .006), w, True), 0, -7, True); put(s, L("S_BerlinSpot_BusFire", 4, -7, 2, 60, 1500) * w, 0, -14, True); return s


@snd("hurt", "C", "small")
def f(r):
    s = buf(.4); put(s, knock(r, 620, .012), 0, 0); put(s, R(r, "S_KU_Crush_Stump_*", 6, .05, 400), 0, -3)
    n = int(.26 * SR); put(s, stridulate(r, .26, np.linspace(300, 105, n), (1100, 1850, 3000), 8) * env(.26, (0, 0), (.02, 1), (.14, .7), (.26, 0)), .03, 1); return s


@snd("hurt", "C", "plate")
def f(r):
    s = buf(.7); put(s, knock(r, 335, .02, .9), 0, 1); put(s, knock(r, 810, .012), 0, -3); put(s, R(r, "bullet_impact_wood_light_*", 4, .12), 0, -2)
    t, g = .1, .115                                                                                 # the bullet drops and rolls away
    while t < .62: put(s, chitin(r, 1500, 2100, .012), t, -5 - 12 * t); t += g; g *= .76; g = max(g, .016)
    return s


@snd("hurt", "C", "big")
def f(r):
    s = buf(1.); put(s, R(r, "S_KU_Crush_Stump_*", -3, .22), 0, -1); put(s, knock(r, 178, .035), 0, 0); put(s, R(r, "bullet_impact_wood_heavy_*", 0, .2), 0, -2)
    n = int(.78 * SR); put(s, stridulate(r, .78, np.linspace(210, 48, n), (560, 1150, 2100), 7) * env(.78, (0, 0), (.05, 1), (.4, .7), (.78, 0)), .1, -3); return s


@snd("hurt", "C", "burning")
def f(r):
    s = buf(4); w = surge(r, 4, .2); put(s, cloud(r, 4, 24 * w, lambda g: knock(g, g.uniform(380, 1300), .01), w, True, 40), 0, 0, True)                 # husks pop
    for i in range(7): t = (i + r.uniform(0, .7)) * 4 / 7; put(s, stridulate(r, .3, np.linspace(230, 80, int(.3 * SR)), (1000, 1800, 2900), 8) * np.hanning(int(.3 * SR)), t, r.uniform(-6, -1), True)
    put(s, L("S_BerlinSpot_BusFire", 4, -9, 8, 50, 900), 0, -16, True); return s


@snd("hurt", "E", "small")
def f(r):
    s = buf(.4); put(s, R(r, "metal_tin_impacts_soft_*", 2, .08), 0, -5); x = R(r, "dog_bark_small_0[13567]", 5, .34); put(s, k.glide(x, 6, -5), .004, 0); put(s, tract(k.glide(R(r, "goat_call_0[23]", 7, .28), 4, -4), 1500, .8), .04, -5); return s


@snd("hurt", "E", "plate")
def f(r):
    s = buf(.7); put(s, R(r, "bullet_impact_metal_heavy_0[123478]", -1, .5), 0, 0); put(s, ring_modes(610, .6, r, .09, (1, 2.76, 5.4), .6, .006), 0, -4)
    x = k.glide(R(r, "bullet_flyby_slow_0[12]", 3, .5, 400, 6000, start=False), 5, -9); put(s, k.fade(x, .02, .15), .04, -3); put(s, R(r, "metal_tin_impacts_wobble_bend_*", 2, .3), .02, -9); return s


@snd("hurt", "E", "big")
def f(r):
    s = buf(1.); put(s, R(r, "metal_tin_impacts_wobble_bend_*", -5, .5), 0, -1); put(s, R(r, "metal_drum_impact_thud_*", 0, .5), 0, 0)
    x = R(r, "bird_black_swan_honk_call_0[2456]", -8, .8); y = R(r, "goat_call_0[1456]", -9, .8); put(s, k.glide(fit(x, .8), 3, -4) * env(.8, (0, .4), (.1, 1), (.8, 0)), .08, 0); put(s, k.glide(fit(y, .8), 2, -5) * env(.8, (0, .4), (.1, 1), (.8, 0)), .1, -4); return s


@snd("hurt", "E", "burning")
def f(r):
    s = buf(4)
    for i in range(9): t = i * 4 / 9 + r.uniform(0, .3); x = R(r, "RunOverScream_*", r.uniform(-3, 7), .9, 250, 4500, start=False); y = talk(x, .5 * white(r, len(x) / SR) + osc(np.linspace(1, .8, len(x)) * r.uniform(170, 330), "saw"), 24, 200, 6000); put(s, k.fade(y, .06, .3), t, r.uniform(-8, -1), True)
    put(s, L("S_BerlinSpot_BusFire", 4, 0, 11, 90, 6000), 0, -7, True); put(s, L("S_ParisLiving_Flag", 4, -3, 5, 60, 1800), 0, -8, True); return s
