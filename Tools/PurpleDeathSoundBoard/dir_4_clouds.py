"""Rows move_clouds, move_flyer."""
from dir_4_core import *

# ============================================================ CLOUDS
say("move_clouds", "B", "Rolling glass", "Thousands of glass beads pour over each other in surges, with a few large hollow spheres knocking among them.", "struck glass of all sizes, ground glass, ice")
say("move_clouds", "C", "Burr cloud", "Dry spiked balls bump and hook into each other in passing waves, with quiet between them, like burrs rolling over a wooden floor.", "tearing hooks, hollow knocks, dry reeds, metal filings")
say("move_clouds", "D", "One lung", "The whole cloud breathes as one large animal, with a slow purr under it; the breath never comes twice the same.", "breath, a low purr, hollow space")
say("move_clouds", "E", "Whispering eaten", "The soldiers it has eaten breathe and murmur in it, many at once, no words; on a victim they whisper fast and cry out. The Rust Swarm drags the tanks it ate.", "murmuring and whispering throats, screams turned to air, rattling hull, lost radio")

PURPLE = 4711                                                       # moving and feeding are the same swarm: same seed for the bodies


def surge(rng, s, lo=.3, hi=1., speed=(.25, .9)):
    """Uneven swells of a cloud that rolls over itself."""
    return lo + (hi - lo) * np.clip(.5 + .62 * smooth(rng, int(round(s * SR)), *speed), 0, 1) ** 1.3


def beads(rng, s, rate, w, lo=1100, hi=3600):
    b = cloud(rng, s, rate * w, ding(lo, hi, .007), w, True, 40)
    return tract(b, 1500 + 1300 * (w - w.min()) / np.ptp(w), 1.1, True)


def spheres(rng, s, times, lo=330, hi=620):
    b = buf(s)
    for t in times:
        f = np.exp(rng.uniform(np.log(lo), np.log(hi))); g = rng.uniform(.4, 1)
        for j, d in enumerate((0, .07, .115, .145)[: rng.integers(2, 5)]): pd.add(b, glass(rng, f * .97, f * 1.03, .035) * g * .62 ** j, (t + d * rng.uniform(.9, 1.4)) % s, True)     # one knocks against another and rattles off
    return pd.unit(b)


@snd("move_clouds", "B", "purple")
def f(r):
    g = np.random.default_rng(PURPLE); w = surge(r, 8, .22); s = buf(8)
    put(s, beads(g, 8, 330, w), 0, 0, True); put(s, spheres(g, 8, np.arange(13) * 8 / 13 + g.uniform(0, .4, 13)), 0, -3, True)
    x = grains(np.concatenate([R(g, "footstep_ice_crunchy_land_*", -6, start=False) for _ in range(4)]), g, 8, .1, 60, 1, (-6, 0), True); put(s, tract(x, 420 + 500 * w, .7, True) * w, 0, -5, True)     # the weight that rolls
    return s


@snd("move_clouds", "B", "feeding")
def f(r):
    g = np.random.default_rng(PURPLE); w = surge(r, 4, .5, 1, (.8, 3)); s = buf(4)
    put(s, beads(g, 4, 520, w, 1300, 4200), 0, -1, True); put(s, spheres(g, 4, g.uniform(0, 4, 16), 400, 800), 0, -5, True)
    T = random_times(r, np.full(4 * SR, 7.)); put(s, lay(buf(4), r, T, lambda q: R(q, "footstep_ice_crack_spilt_01_short|S_SmallArms_Impact_Flesh*|footstep_ice_crunchy_land_*", q.uniform(-3, 3), .22, 200, 5000), None, True), 0, -1, True)      # bites
    put(s, purr(r, 4, 17, w, 160, 1400, .012, True), 0, -8, True); return s


@snd("move_clouds", "B", "rust")
def f(r):
    s = buf(8); w = .35 + .65 * wave(8, 5, 1.2)                                                    # a pestle turns glass on iron
    x = np.concatenate([R(r, "footstep_concrete_slide_*|S_KU_Crush_Rock_*", -3, start=False) for _ in range(10)]); x = grains(x, r, 8, .05, 110, 1, (-4, 3), True)
    put(s, tract(x, 700 + 900 * wave(8, 5, 1, .2), .6, True) * w, 0, 0, True)
    n = 8 * SR; put(s, seam(bowed(np.full(n, 168.), 8, r, (1, 1.58, 2.24, 3.4, 4.9), 1.)) * w * np.clip(smooth(r, n, 6, 26), 0, 1), 0, -5, True)
    put(s, cloud(r, 8, 9 * w, lambda g: ring_modes(g.uniform(380, 900), .4, g, .06, (1, 2.76, 5.4), .6, .01), None, True), 0, -9, True); return s


@snd("move_clouds", "B", "fog")
def f(r):
    s = buf(10); w = surge(r, 10, .55, 1, (.1, .4)); F = np.geomspace(400, 1150, 18); r.shuffle(F)
    for i in range(18):                                                                          # vessels that are breathed on, not struck; never a chord
        n = int(r.uniform(.6, 1.1) * SR); d = n / SR; f = F[i] * np.linspace(1, r.choice((.93, 1.07)), n)
        x = bowed(f, d, r, (1, 2.32, 4.25), .9) + .7 * tract(r.normal(0, 1, n), 2.32 * f, .25); put(s, x * np.hanning(n) ** 1.3, (i + r.uniform(0, .5)) * 10 / 18, r.uniform(-14, -10), True)
    put(s, cloud(r, 10, 26 * w, lambda g: ring_modes(np.exp(g.uniform(np.log(1200), np.log(3300))), .25, g, .03, (1, 2.32), .4), w, True, 90), 0, 0, True); put(s, tract(white(r, 10), 700 + 500 * w, .7, True) * w, 0, -12, True)
    return space(s, r, 1.0, .2, 200, 2500, ring=True)


def hooks(rng, s, tears, w, lo=500, hi=2300):
    """Little hooks that let go in rows: each tear is a quick run of dry snaps through a hollow body."""
    b = buf(s); P = [knock(rng, np.exp(rng.uniform(np.log(lo), np.log(hi))), .004) for _ in range(40)]
    for t in random_times(rng, tears * w):
        n = rng.integers(7, 30); d = rng.uniform(.05, .22); g = w[int(t * SR)] * rng.uniform(.3, 1); q = np.linspace(0, 1, n) ** rng.uniform(.6, 1.5)
        for i in range(n): pd.add(b, P[rng.integers(40)] * g * np.sin(np.pi * (i + .7) / (n + .5)) * rng.uniform(.5, 1), t + d * q[i], True)
    return pd.unit(b)


def balls(rng, s, rate, w, lo=170, hi=420): return cloud(rng, s, rate * w, lambda g: knock(g, g.uniform(lo, hi), .022), w, True, 30)


@snd("move_clouds", "C", "purple")
def f(r):
    g = np.random.default_rng(PURPLE); s = buf(8); t8 = tt(8); w = np.zeros(len(t8))              # waves of bodies pass, with room between them
    P = ((.6, .5, 1.), (2.1, .4, .75), (3.6, .6, 1.), (5.35, .42, .8), (6.95, .55, .95))
    for c, d, a in P: w += a * np.exp(-.5 * (((t8 - c + 4) % 8 - 4) / (.55 * d)) ** 2)
    put(s, hooks(g, 8, 24, w, 380, 1500), 0, -4, True)                                             # hooks tear loose
    for c, d, a in P:
        for i in range(int(13 * a)):                                                               # bodies bump: a hollow double knock, low
            t = c + g.normal(0, .5 * d); f = np.exp(g.uniform(np.log(150), np.log(380)))
            put(s, knock(g, f, .03), t % 8, r.uniform(-9, 0) + 6 * (a - 1), True); put(s, knock(g, 1.24 * f, .02), (t + g.uniform(.035, .07)) % 8, -7 + 6 * (a - 1), True)
    put(s, cloud(g, 8, 9, lambda q: knock(q, q.uniform(400, 1100), .008), None, True), 0, -17, True); floor(s, r, -40, 200, 1500); return s      # stragglers between the waves


@snd("move_clouds", "C", "feeding")
def f(r):
    g = np.random.default_rng(PURPLE); w = surge(r, 4, .45, 1, (.9, 3.5)); s = buf(4)
    put(s, hooks(g, 4, 30, w, 600, 2700), 0, 0, True); put(s, balls(g, 4, 30, w, 220, 520), 0, -4, True)
    put(s, lay(buf(4), r, random_times(r, np.full(4 * SR, 8.)), lambda q: R(q, "bone_break_neck_snap_crack_0[24]|S_KU_Crush_Stump_*|knife_hit_small_04", q.uniform(-6, 0), .14, 250, 5000), None, True), 0, -1, True); return s


@snd("move_clouds", "C", "rust")
def f(r):
    s = buf(8); w = np.zeros(8 * SR)                                                                # filings jump to a magnet: they gather, clap together, crawl on
    for t in (.7, 1.9, 2.75, 4.2, 5.3, 6.1, 7.4):
        n = int(.55 * SR); q = np.linspace(0, 1, n); np.maximum.at(w, (int(t * SR) - n + np.arange(n)) % len(w), q ** 3); m = int(.25 * SR); np.maximum.at(w, (int(t * SR) + np.arange(m)) % len(w), np.linspace(1, 0, m) ** 2)
    P = lambda g: ring_modes(np.exp(g.uniform(np.log(900), np.log(3000))), .08, g, .008, (1, 2.76, 5.4), .5, .02)
    put(s, cloud(r, 8, 40 + 480 * w, P, .36 + .7 * w, True, 40), 0, 0, True)
    for t in (.7, 1.9, 2.75, 4.2, 5.3, 6.1, 7.4): put(s, R(r, "metal_tin_impacts_soft_*|bullet_impact_metal_heavy_*", -7, .16, 120, 2500), t - .01, r.uniform(-9, -4), True)
    put(s, seam(stridulate(r, 8, 34, (420, 930, 1700), 1.5)) * (.1 + .7 * w), 0, -13, True); return s


@snd("move_clouds", "C", "fog")
def f(r):
    s = buf(10); w = surge(r, 10, .4, 1, (.12, .5))                                              # needles grow, as frost on a window
    x = np.concatenate([k.raw("footstep_ice_crack_spilt_01_long"), k.raw("footstep_ice_crack_spilt_01_short")])
    put(s, grains(pd.band(x, 300, 4500), r, 10, .16, 16, 1, (-9, -2), True) * w, 0, -2, True); put(s, cloud(r, 10, 34 * w, lambda g: chitin(g, 1100, 2800, .003), w, True), 0, -3, True)
    put(s, cloud(r, 10, 5 * w, lambda g: knock(g, g.uniform(300, 600), .02), w, True), 0, -7, True); floor(s, r, -32, 200, 1100); return s


def lung(rng, s, points, w, low=1., grit=.5):
    """points: (second, Hz of the throat, loudness), round the ring."""
    c = np.exp(loopenv(s, *[(p[0], np.log(p[1] * low)) for p in points])); g = loopenv(s, *[(p[0], p[2]) for p in points]); m = int(.12 * SR); g = signal.fftconvolve(np.tile(g, 3), np.hanning(m) / np.hanning(m).sum(), "same")[len(g): 2 * len(g)]
    return breath(rng, s, c, g, .42, grit, True), g


@snd("move_clouds", "D", "purple")
def f(r):
    g = np.random.default_rng(PURPLE); s = buf(8)
    b, e = lung(g, 8, [(0, 420, .1), (.7, 760, .8), (1.25, 980, .5), (1.6, 700, .12), (2.0, 600, .95), (3.1, 330, .35), (3.7, 380, .1), (4.2, 820, .55), (4.6, 900, .15), (4.9, 640, .75), (5.6, 460, .4), (5.9, 560, .65), (7.0, 300, .22)], None)
    put(s, b, 0, 0, True); put(s, purr(g, 8, 21 + 5 * e, .08 + .92 * (1 - e / e.max()) ** 1.5, 120, 1000, .016, True), 0, -4, True)                           # purrs when it does not breathe
    put(s, tract(white(g, 8), 1500, .25, True) * e * np.clip(smooth(g, 8 * SR, 5, 22), 0, 1), 0, -11, True); return np.roll(space(s, r, .3, .15, 120, 1500, ring=True), -int(2.3 * SR))        # the loop point lies inside a breath


@snd("move_clouds", "D", "feeding")
def f(r):
    g = np.random.default_rng(PURPLE); s = buf(4)
    b, e = lung(g, 4, [(0, 500, .2), (.3, 1100, .9), (.6, 560, .3), (.85, 1200, 1.), (1.2, 480, .3), (1.6, 900, .8), (2.1, 420, .25), (2.4, 1150, 1.), (2.75, 600, .3), (3.1, 1000, .9), (3.6, 430, .3)], None, 1.1, .8)
    put(s, b, 0, -2, True); put(s, purr(g, 4, 27, .4 + .6 * e, 150, 1500, .012, True), 0, 0, True)
    for t in (.1, .72, 1.45, 2.25, 2.98, 3.5): put(s, k.glide(R(r, "bullet_impact_mud_*|bullet_impact_body_flesh_*", -7, .3, 60, 2000), 0, -6), t, -3, True)                       # gulps
    return np.roll(s, -int(.86 * SR))


@snd("move_clouds", "D", "rust")
def f(r):
    s = buf(8); w = surge(r, 8, .3, 1, (.2, .7))                                                    # a magnet as big as a house leans on steel
    h = L("background_hum_engine_motor_ambience_03", 8, -5, 0, 60, 900, .6); put(s, h * w * (.6 + .4 * osc(np.full(8 * SR, 2.5))), 0, -4, True)
    for i, p in enumerate((.3, 1.6, 2.9, 4.1, 5.4, 6.6)): x = R(r, "metal_low_creaking_ship_structure_0[36789]|metal_low_creak_squeak_*", -2, 1.5, 110, 3000, start=False); put(s, k.fade(x, .3, .4), p, -1, True)
    put(s, purr(r, 8, 13, w, 90, 900, .02, True), 0, -6, True); return space(s, r, .7, .3, 80, 1500, ring=True)


@snd("move_clouds", "D", "fog")
def f(r):
    s = buf(10); b, e = lung(r, 10, [(0, 300, .05), (1.8, 620, .6), (2.4, 560, .15), (3.2, 420, .9), (5.0, 260, .12), (6.4, 540, .5), (7.0, 500, .1), (7.8, 360, .8), (9.4, 240, .1)], None, .9, .15)
    put(s, b, 0, 0, True); put(s, L("wind_cold_howling_haunted_loop_02", 10, -7, 2, 80, 900) * (.4 + e), 0, -8, True); return space(s, r, 1.6, .45, 80, 1400, ring=True)


def murmur(rng, s, voices, pace=(.7, 1.7)):
    """Long breaths of many throats, half air and half voice, that melt into each other. No consonants, no beginnings."""
    b = buf(s); V = ((730, 1090, 2440), (300, 870, 2240), (570, 840, 2410), (440, 1020, 2240), (530, 1540, 2480))
    for _ in range(voices):
        t = rng.uniform(0, s); stop = t + s; low = rng.uniform(68, 128); size = rng.uniform(.75, 1.05)
        while t < stop:
            n = int(rng.uniform(*pace) * SR); d = n / SR; v = [tuple(size * f for f in V[rng.integers(5)]) for _ in range(3)]
            pd.add(b, throat(low * np.linspace(1, rng.uniform(.82, 1.1), n), d, rng, v, .25, rng.uniform(.5, 1.6)) * np.hanning(n) * rng.uniform(.4, 1), t % s, True); t += d * rng.uniform(.6, .95)
    return pd.band(b, 90, 3800)


@snd("move_clouds", "E", "purple")
def f(r):
    g = np.random.default_rng(PURPLE); s = buf(8)
    put(s, pd.band(murmur(g, 8, 6, (.6, 1.3)), 330, 4200), 0, 0, True)
    x = np.concatenate([R(g, "RunOverScream_Male_*", -9, 1.6, start=False) for _ in range(5)]); x = k.seamless(np.tile(x, 2), 8, .6); put(s, pd.band(freeze(x, g, 8, 2.), 150, 2200) * surge(r, 8, .3, 1, (.2, .7)), 0, -9, True)      # far behind: a scream made of air
    return space(s, r, .5, .3, 150, 2000, ring=True)


@snd("move_clouds", "E", "feeding")
def f(r):
    g = np.random.default_rng(PURPLE); s = buf(4)
    put(s, whisper(g, 4, 3, (6, 10.), 1.1), 0, -2, True); put(s, murmur(g, 4, 7, (.35, .9)), 0, 0, True)
    for t in (.15, 1.0, 1.75, 2.7, 3.3): x = R(r, "RunOverScream_*", r.uniform(-6, 0), .55, start=False); put(s, k.fade(talk(x, white(r, len(x) / SR) + 2 * osc(np.linspace(150, 110, len(x)), "saw"), 20, 200, 5000), .05, .15), t, r.uniform(-6, -2), True)
    put(s, lay(buf(4), r, random_times(r, np.full(4 * SR, 6.)), lambda q: R(q, "S_SmallArms_Impact_Flesh*", -3, .18), None, True), 0, -7, True); return s


@snd("move_clouds", "E", "rust")
def f(r):
    s = buf(8); w = surge(r, 8, .3, 1, (.25, .8))
    put(s, L("S_BerlinSpot_FuselageRattle", 8, -1, 3, 150, 4500) * w, 0, 0, True)
    for t in (.4, 1.5, 2.3, 3.6, 4.7, 5.9, 6.8): put(s, k.fade(R(r, "metal_scrape_deep_grind_squeak_*|chair_frame_metal_creak_squeak_0[4-9]|metal_tin_impacts_wobble_bend_*", r.uniform(-5, 2), .8, 200, 4000, start=False), .05, .2), t, r.uniform(-6, -2), True)
    put(s, L("S_Engine_GasHeavy_1", 8, -5, 0, 60, 1200) * (1.2 - w), 0, -7, True)                  # an engine that starts to turn and forgets it
    return s


@snd("move_clouds", "E", "fog")
def f(r):
    s = buf(10); w = surge(r, 10, .15, 1, (.12, .5)); put(s, L("S_BerlinSpot_RadioStatic", 10, -3, 5, 250, 2600) * w, 0, -9, True)
    put(s, radio(whisper(r, 10, 2, (2.5, 4.5), 1.)) * (1.2 - w), 0, 0, True); put(s, L("S_BerlinSpot_BellSway", 10, -5, 8, 100, 1200), 0, -8, True); return space(s, r, 1.2, .4, 200, 1800, ring=True)


# ============================================================ FLYER and HUSKS
say("move_flyer", "A", "Living bellows", "A bladder is squeezed and lets its air go, again and again; the tank runs on muscles that beat like pistons, the men drag wet boots.", "leather, compressed air, flesh hits, mud steps")
say("move_flyer", "C", "Shell wings", "Heavy wing cases clatter as a beetle taking off; the tank is a drum full of hard legs, the squad clicks in all its joints.", "hollow knocks, dry reeds, wood, bones")
say("move_flyer", "D", "Air whale", "Slow strokes of something enormous push the air away; the tank growls from its chest, the squad breathes and steps as one body.", "deep air, breath, low growl")
say("move_flyer", "E", "Dead engines", "Engines that were eaten run again and stumble, a human groan speaking through the exhaust; the squad walks in its old boots and gas masks.", "tank and truck engines, slowed screams, tins, boots, breath through a mask")


@snd("move_flyer", "A", "carrier")
def f(r):
    s = buf(6)
    for i in range(5):
        t = .1 + 1.2 * i; x = np.concatenate([R(r, "foley_leather_stretch_couch_chair_01|foley_leather_stretch_couch_chair_1*", -8, .45, 120, 3000, start=False) for _ in range(2)])[: int(.5 * SR)]
        put(s, k.glide(k.fade(x, .1, .1), -2, 4), t, -5, True); put(s, R(r, "bullet_impact_body_thump_*", -7, .4), t + .42, -3, True)
        n = int(.62 * SR); put(s, breath(r, .62, np.geomspace(1150, 340, n), env(.62, (0, 0), (.03, 1), (.2, .7), (.62, 0)), .5, .8), t + .42, 0, True)               # and the air goes down
        put(s, R(r, "footstep_mud_walk_*", -5, .2), t + 1.0, -10, True)
    return s


@snd("move_flyer", "A", "husktank")
def f(r):
    s = buf(6); T = np.arange(48) * .125; b = buf(6); P = [k.fade(R(r, "bullet_impact_body_thump_*|bullet_impact_body_flesh_0[14]", a, .16, 60, 2600), .001, .06) for a in (-3, -6, -4, -8)]
    for i, t in enumerate(T): pd.add(b, P[i % 4] / np.abs(P[i % 4]).max() * (1, .6, .85, .5)[i % 4] * r.uniform(.8, 1), t + .03 + r.uniform(-.006, .006), True)              # four muscles, one after the other
    put(s, b, 0, 0, True)
    for t in T[::2]: put(s, R(r, "footstep_mud_walk_*|water_splash_small_item_*", -6, .11, 250, 3500), t + .09, r.uniform(-11, -7), True)                                       # valves
    x = np.concatenate([R(r, "footstep_mud_run_*", -7, .5, start=False) for _ in range(18)]); put(s, k.seamless(x, 6, .4), 0, -10, True); return s


@snd("move_flyer", "A", "husksquad")
def f(r):
    s = buf(6)
    for m in range(6):
        c = r.integers(5, 8); ph = r.uniform(0, 6 / c)
        for i in range(c):
            t = (ph + i * 6 / c + r.normal(0, .05)) % 6; a = r.uniform(-7, 0)
            put(s, R(r, "footstep_mud_walk_*", r.uniform(-5, -1), .3, 80, 4000), t, a, True)
            if i % 2: x = k.stretched(R(r, "footstep_mud_walk_*", -4, .35, 150, 2200, start=False), 1.6, .08, r); put(s, k.fade(x, .08, .15), (t + .2) % 6, a - 7, True)         # one leg is dragged
    for t in r.uniform(0, 6, 7): put(s, R(r, "foley_sports_bag_movements_*", -4, .5, 100, 2500), t, -9, True)
    floor(s, r, -40); return s


@snd("move_flyer", "C", "carrier")
def f(r):
    s = buf(6); w = .55 + .45 * wave(6, 4); rate = 15 + 3 * w
    put(s, lay(buf(6), r, regular(rate, True), lambda g: knock(g, g.uniform(210, 300), .013), w, True, 16, .25), 0, 0, True)
    x = grains(R(r, "S_KU_Crush_Reeds_*", -7), r, 6, .05, 70, 1, (-3, 2), True); g = np.clip(np.sin(TAU * np.cumsum(rate * round(rate.mean() * 6) / (rate.mean() * 6)) / SR), 0, 1); put(s, pd.band(x, 250, 3500) * g * w, 0, -4, True)
    put(s, cloud(r, 6, 6, lambda g: chitin(g, 800, 1800, .008), None, True), 0, -10, True); return s


@snd("move_flyer", "C", "husktank")
def f(r):
    s = buf(6); w = .5 + .5 * wave(6, 12, 1.)                                                      # hard legs run round in a drum
    b = cloud(r, 6, 130 * w, lambda g: chitin(g, 600, 1900, .004), w, True); d = lambda f, q: resonate(np.tile(b, 2), f, q)[len(b):]
    put(s, .35 * b + pd.unit(d(143, 9)) + .8 * pd.unit(d(236, 9)) + .5 * pd.unit(d(515, 10)), 0, 0, True)
    for i in range(24): put(s, R(r, "bullet_impact_wood_light_*", -1 + i % 2 * 3, .1, 120, 4000), .05 + .25 * i, -5 - 3 * (i % 2), True)                                       # links of the track
    put(s, grains(R(r, "footstep_gravel_slide_*", -5), r, 6, .1, 30, 1, (-3, 1), True), 0, -12, True); return s


@snd("move_flyer", "C", "husksquad")
def f(r):
    s = buf(6)
    for m in range(6):
        c = r.integers(5, 8); ph = r.uniform(0, 6 / c)
        for i in range(c):
            t = (ph + i * 6 / c + r.normal(0, .05)) % 6; a = r.uniform(-7, 0)
            put(s, R(r, "footstep_gravel_slide_*", -2, .25, 200, 4000), t, a - 5, True)
            for j in range(r.integers(2, 5)): put(s, knock(r, r.uniform(450, 1100), .007), (t + .05 + .045 * j * r.uniform(.7, 1.4)) % 6, a - 2 * j, True)                    # ankle, knee, hip
    for t in r.uniform(0, 6, 5): b = buf(.4); lay(b, r, regular(env(.4, (0, 24), (.4, 17))), lambda g: chitin(g, 1300, 2300, .004)); put(s, b, t, -8, True)                 # teeth
    floor(s, r, -42); return s


@snd("move_flyer", "D", "carrier")
def f(r):
    s = buf(6)
    for i in range(3):
        n = int(1.5 * SR); q = np.linspace(0, 1, n)
        put(s, tract(white(r, 1.5), 170 + 520 * np.sin(np.pi * q ** .6) ** 2, .6) * np.sin(np.pi * q ** .7) ** 1.7, .1 + 2 * i, 0, True)
        put(s, tract(white(r, .9), np.linspace(420, 200, int(.9 * SR)), .5) * np.hanning(int(.9 * SR)), 1.3 + 2 * i, -7, True)                                                 # back stroke
        put(s, pd.band(on(k.raw("cinematic_deep_bass_pass_whoosh_01"))[: int(1.6 * SR)], 40, 500), .1 + 2 * i, -6, True)
    put(s, purr(r, 6, 9, .4 + .6 * wave(6, 3), 90, 700, .03, True), 0, -9, True); return np.roll(space(s, r, .6, .25, 70, 1300, ring=True), -int(.7 * SR))                       # the loop point lies inside a stroke


@snd("move_flyer", "D", "husktank")
def f(r):
    s = buf(6); w = .55 + .45 * wave(6, 4, 1.); x = throat(np.full(6 * SR, 41.), 6, r, ((330, 640, 1500), (420, 900, 1900), (300, 700, 1400), (330, 640, 1500)), .6, .3)
    put(s, seam(x, 40) * w, 0, -1, True); put(s, purr(r, 6, 20.5, w, 105, 1100, .013, True), 0, 0, True)
    for i in range(4): put(s, breath(r, .5, np.geomspace(700, 380, int(.5 * SR)), env(.5, (0, 0), (.08, 1), (.5, 0)), .4, .6), .6 + 1.5 * i, -5, True)                         # blows off
    put(s, pd.noise(r, len(s), 40, 130), 0, -9, True); return s


@snd("move_flyer", "D", "husksquad")
def f(r):
    s = buf(6)
    for i in range(5):
        t = .1 + 1.2 * i
        for j in range(5): put(s, R(r, "bullet_impact_body_thump_*|footstep_ice_crunchy_land_0[124]", -6, .3, 50, 1400), t + r.uniform(0, .05), -4, True)                     # all of them at once
        d = .5; n = int(d * SR); put(s, breath(r, d, np.linspace(420, 760, n) if i % 2 == 0 else np.linspace(620, 330, n), np.hanning(n), .35, .3), t + .45, -3 if i % 2 else -5, True)
    floor(s, r, -30, 60, 400); return space(s, r, .5, .2, 70, 1300, ring=True)


@snd("move_flyer", "E", "carrier")
def f(r):
    s = buf(6); g = np.clip(.75 + .5 * smooth(r, 6 * SR, .8, 5), .05, 1.2)                          # an aero engine that misses strokes
    x = L("engine_generator_loop_03", 6, 2, 0, 80, 4000, .5); put(s, x * g, 0, -6, True); rate = 13 + 2.2 * smooth(r, 6 * SR, .3, 1.2)
    put(s, lay(buf(6), r, regular(rate, True), lambda q: tract(white(q, .07), 420, .7) * np.hanning(int(.07 * SR)), g, True, 12, .3), 0, 0, True)                             # propeller
    for t in (.7, 2.1, 2.9, 4.4, 5.3): put(s, R(r, "metal_tin_impacts_soft_*|metal_tin_impacts_wobble_bend_*", -4, .4, 200, 3500), t, r.uniform(-10, -5), True)              # hooks and chains hang down
    return s


@snd("move_flyer", "E", "husktank")
def f(r):
    s = buf(6); e = L("S_Medium_Tank_Driving_Slow", 6, 1, 8, 95); m = np.concatenate([k.stretched(R(r, "RunOverScream_Male_*", -14, None, start=False), 1.3, .12, r) for _ in range(4)]); m = k.seamless(np.tile(m, 2), 6, .5)
    put(s, e, 0, -3, True); put(s, seam(talk(m, e + .3 * osc(np.full(len(e), 58.), "saw"), 20, 120, 4000, 20), 20), 0, -1, True)
    for i in range(5): put(s, R(r, "metal_sheet_impacts_*|metal_tin_impacts_deep_*", -5, .4, 120, 3000), .35 + 1.17 * i + r.uniform(0, .2), -7, True)
    return s


@snd("move_flyer", "E", "husksquad")
def f(r):
    s = buf(6)
    for m in range(6):
        c = r.integers(5, 8); ph = r.uniform(0, 6 / c)
        for i in range(c):
            t = (ph + i * 6 / c + r.normal(0, .05)) % 6; a = r.uniform(-7, 0); put(s, R(r, "footstep_concrete_slide_0[12478]", -3, .2, 120, 4500), t, a, True)
            if r.random() < .35: put(s, R(r, "metal_tin_impacts_soft_*", r.uniform(-2, 4), .2, 300, 4500), (t + .06) % 6, a - 7, True)
    for i in range(3):
        n = int(.7 * SR)
        put(s, tract(white(r, .7), np.linspace(700, 1100, n), .4) * np.hanning(n) + .7 * tract(white(r, .7), np.linspace(1900, 2300, n), .3) * np.hanning(n), .3 + 2 * i, -3, True); put(s, throat(np.linspace(92, 78, n), .7, r, ((420, 800, 2200), (360, 640, 2100)), .4, .5) * np.hanning(n) ** .8, 1.2 + 2 * i, -5, True)
    floor(s, r, -42); return s
