"""Row ab_cloud."""
from dir_4_core import *
say("ab_cloud", "A", "Skin and juice", "Skin that stretches and parts, acid that eats through steel, a wet sigh that sinks down, a sucker that lets go.", "leather, flesh, mud, hiss, droplets")
say("ab_cloud", "B", "Glass rain", "One glass body splits into two that ring apart; glass dust sands a wreck away and later falls like fine sleet.", "rubbed and struck glass, ice, splinters")
say("ab_cloud", "C", "Husks", "A rattle that divides into two, jaws that chew sheet metal like locusts, empty husks that sink to the ground, claws that unhook.", "dry clicks, hollow knocks, chewed metal, reeds")
say("ab_cloud", "E", "Scrapyard", "A voice that splits into two stations, saws and a hull that caves in, steam let off over hanging cups, a bomb rack that opens.", "lost radio, saw, sheet metal, steam, lamp glass, tin")


@snd("ab_cloud", "A", "replicate")
def f(r):
    s = buf(1.3); x = np.concatenate([R(r, "foley_leather_stretch_couch_chair_*", -2, .4, start=False) for _ in range(4)]); put(s, fit(k.glide(x, -5, 7), .55) * rise(.55, .6), 0, -2)
    put(s, k.glide(k.stretched(R(r, "footstep_mud_walk_*", -2, .4, start=False), 1.4, .08, r)[: int(.55 * SR)], -5, 5) , .02, -4)
    put(s, pd.tear(r, .2, 260, 500, 3600), .5, -2); put(s, R(r, "S_SmallArms_Impact_Flesh*", 1, .3), .56, 0)
    for t, p in ((.72, -5), (.9, 2)): put(s, k.glide(R(r, "bullet_impact_mud_*", p, .3), 0, 5), t, -2)                                                                                # two bodies, one low, one high
    return s


@snd("ab_cloud", "A", "disintegrate")
def f(r):
    s = buf(2.4); g = env(2.4, (0, .3), (.25, 1), (1.8, .9), (2.4, 0)); n = len(s)
    put(s, tract(white(r, 2.4), 2400 - 900 * rise(2.4), .5) * g * np.clip(.55 + .6 * smooth(r, n, 25, 110), 0, 1), 0, -2)                                                               # acid
    put(s, cloud(r, 2.4, 17 * g, lambda q: k.glide(R(q, "bullet_impact_mud_*|footstep_mud_run_*", -4, .18, 100, 2500), 0, 7), g), 0, 0)
    for t in (.4, .95, 1.4, 1.75): put(s, k.fade(R(r, "metal_tin_impacts_wobble_bend_*|metal_low_creak_squeak_*", -6, .6, 100, 2500, start=False), .05, .2), t, -2)                        # steel goes soft
    return s


@snd("ab_cloud", "A", "settle")
def f(r):
    s = buf(3.); put(s, R(r, "bullet_impact_mud_*", -4, .3), 0, -3); n = int(1.7 * SR); put(s, breath(r, 1.7, np.geomspace(1300, 330, n), env(1.7, (0, 0), (.12, 1), (1.7, 0)), .5, .7), 0, 0); put(s, k.glide(R(r, "footstep_water_splash_heavy_wading_*", -5, .8), 2, -6), .05, -3)
    for t in np.sort(r.uniform(.8, 2.8, 26)): put(s, R(r, "water_drop_drip_single_*", r.uniform(-10, -3), .15, 250, 5000), t, r.uniform(-16, -8)); 
    put(s, cloud(r, 1.9, 9, ding(1500, 3000, .05, None, False)), 1.05, -11); return s


@snd("ab_cloud", "A", "drop")
def f(r):
    s = buf(.9); put(s, k.glide(R(r, "footstep_mud_land_*", 1, .3), -4, 7), 0, 0); put(s, R(r, "S_SmallArms_Impact_Flesh*", 2, .25), 0, 0); put(s, R(r, "foley_leather_stretch_couch_chair_*", 2, .25), .06, -5)
    put(s, tract(white(r, .6), np.geomspace(900, 420, int(.6 * SR)), .9) * np.hanning(int(.6 * SR)), .2, -7); return s


@snd("ab_cloud", "A", "land")
def f(r):
    s = buf(.6); put(s, R(r, "footstep_mud_land_*", -2, .5), 0, 0); put(s, R(r, "bullet_impact_body_thump_*", -1, .25), 0, -1)
    for t in (.03, .06, .1): put(s, R(r, "footstep_mud_run_*", 3, .12), t, -6)
    put(s, k.glide(R(r, "footstep_mud_walk_*", 2, .2), -3, 5), .27, -9); return s


@snd("ab_cloud", "B", "replicate")
def f(r):
    s = buf(1.3); n = int(.5 * SR); f = np.geomspace(310, 520, n); put(s, (bowed(f, .5, r, (1, 2.32, 4.25), .8) + .6 * tract(white(r, .5), 2.32 * f, .25)) * rise(.5, .7), 0, 0)
    put(s, R(r, "footstep_ice_crunchy_land_*", 4, .1), .5, -2); put(s, shards(r, .4, 25, 1300, 4500, 1.8, .03), .5, -9)
    for f, d, a in ((370, 0, 0), (555, .13, -1)): n = int(.62 * SR); put(s, ring_modes(f, .7, r, .16, (1, 2.32, 4.25), .5) + .35 * pd.unit(bowed(np.full(int(.7 * SR), f), .7, r, (1, 2.32, 4.25), .8)) * env(.7, (0, 0), (.1, 1), (.7, 0)), .52 + d, a)      # two glasses, two notes
    return s


@snd("ab_cloud", "B", "disintegrate")
def f(r):
    s = buf(2.4); g = env(2.4, (0, .35), (.2, 1), (1.7, .9), (2.4, 0)); w = g * np.clip(.55 + .6 * smooth(r, len(s), 2, 7), .1, 1); put(s, cloud(r, 2.4, 420 * w, ding(900, 3600, .005), w, False, 40), 0, 0)                                    # sandblast
    x = np.concatenate([R(r, "knife_cutting_metal_01_loop|metal_scrape_deep_grind_squeak_*", -7, 1., start=False) for _ in range(5)]); put(s, tract(fit(x, 2.4), 900 + 700 * w, .8) * w, 0, -3)
    for t in (.5, 1.1, 1.65): put(s, ring_modes(r.uniform(230, 340), .8, r, .16, (1, 2.76, 5.4), .7, .01), t, -5); put(s, R(r, "footstep_ice_crunchy_land_*", -3, .3), t, -4)              # plates drop out
    return s


@snd("ab_cloud", "B", "settle")
def f(r):
    s = buf(3.); put(s, R(r, "footstep_ice_crunchy_land_*", -1, .25, 150, 4000), 0, -4); n = int(.9 * SR); put(s, tract(white(r, .9), np.geomspace(1900, 700, n), .6) * env(.9, (0, 0), (.04, 1), (.9, 0)), 0, -4)
    g = env(2.9, (0, .3), (.7, 1), (1.6, .7), (2.9, .05)); put(s, cloud(r, 2.9, 75 * g, lambda q: ring_modes(np.exp(q.uniform(np.log(1100), np.log(3800))), .4, q, .05, (1, 1.83, 2.71), .45), g, False, 50, .9), .1, 0); return space(s, r, .7, .2, 400, 4000)


@snd("ab_cloud", "B", "drop")
def f(r):
    s = buf(.9)
    for t, f, a in ((0, 640, 0), (.03, 860, -2), (.075, 760, -4)): put(s, ring_modes(f, .5, r, .06, (1, 1.58, 2.24, 3.4), .75), t, a)
    put(s, R(r, "footstep_ice_crunchy_land_*", 4, .1), 0, -2); f = np.geomspace(800, 420, int(.6 * SR)); put(s, tract(white(r, .6), f, .9) * np.hanning(len(f)), .15, -6); return s


@snd("ab_cloud", "B", "land")
def f(r):
    s = buf(.6)
    for t, a, f in ((0, 0, 610), (.018, -1, 790), (.045, -2, 940), (.085, -4, 720)): put(s, ring_modes(f, .5, r, .075, (1, 2.32, 4.25), .5), t, a)
    put(s, R(r, "footstep_ice_crunchy_land_*", -1, .12), 0, -3); return s


@snd("ab_cloud", "C", "replicate")
def f(r):
    s = buf(1.3); b = buf(.5); lay(b, r, regular(env(.5, (0, 18), (.5, 58))), lambda q: knock(q, q.uniform(560, 800), .008), rise(.5, .7) * .8 + .2); put(s, b, 0, -1); put(s, R(r, "S_KU_Crush_Stump_*", 1, .14), .5, 0)
    for f, rate, d in ((420, 13, .55), (1050, 19, .6)): b = buf(.6); lay(b, r, regular(np.full(int(.6 * SR), float(rate))), lambda q: knock(q, f * q.uniform(.93, 1.07), .012), env(.6, (0, 1), (.6, .15)), False, 12, .2); put(s, b, d, -1)          # two rhythms now
    return s


@snd("ab_cloud", "C", "disintegrate")
def f(r):
    s = buf(2.4); g = env(2.4, (0, .4), (.2, 1), (1.8, .9), (2.4, .05))
    for t in regular(env(2.4, (0, 7), (1.2, 10), (2.4, 6))): t = max(0, t + r.normal(0, .015)); a = 20 * np.log10(g[min(int(t * SR), len(g) - 1)]) + r.uniform(-4, 0); put(s, R(r, "S_KU_Crush_ScrapMetal_*", r.uniform(-1, 5), .08, 250, 5000), t, a); put(s, knock(r, r.uniform(380, 600), .012), t, a - 3); put(s, knock(r, r.uniform(380, 600), .01), t + .045, a - 6)     # bites
    put(s, cloud(r, 2.4, 60 * g, lambda q: chitin(q, 1100, 2900, .004), g), 0, -7); return s


@snd("ab_cloud", "C", "settle")
def f(r):
    s = buf(3.); x = R(r, "S_KU_Crush_Reeds_*", -6, 1.2, 200, 4000); put(s, x, 0, -3); put(s, R(r, "S_KU_Crush_Stump_*", 0, .12), 0, -4)
    g = env(2.9, (0, .2), (.5, 1), (1.4, .7), (2.9, .04)); put(s, cloud(r, 2.9, 48 * g, lambda q: knock(q, q.uniform(500, 1500), .009), g), .1, 0); put(s, cloud(r, 1.6, 6, ding(1500, 2600, .04, None, False)), 1.3, -9); return s


@snd("ab_cloud", "C", "drop")
def f(r):
    s = buf(.9)
    for t, a in ((0, 0), (.035, -1), (.075, -2), (.11, -3), (.16, -5)): put(s, knock(r, r.uniform(480, 760), .012), t, a); put(s, chitin(r, 1300, 2600, .006), t, a - 3)
    b = buf(.55); lay(b, r, regular(env(.55, (0, 42), (.55, 20))), lambda q: chitin(q, 900, 1700, .006), env(.55, (0, 1), (.55, .1))); put(s, b, .2, -6); return s


@snd("ab_cloud", "C", "land")
def f(r):
    s = buf(.6)
    for t in (0, .008, .017, .03, .042, .06): put(s, knock(r, r.uniform(330, 620), .014), t, -20 * t)
    put(s, R(r, "bullet_impact_wood_light_*", -1, .15), 0, -3)
    for t in (.2, .25, .31, .36, .44): put(s, chitin(r, 1000, 2200, .006), t, -6 - 10 * (t - .2))
    return s


@snd("ab_cloud", "E", "replicate")
def f(r):
    s = buf(1.3); x = fit(R(r, "RunOverScream_Male_*", -5, 1.), 1.2); w = np.linspace(0, 1, len(x)) ** 1.5                                   # one voice slides apart into two
    up, dn = k.glide(np.pad(x, (0, SR)), 0, 7, 1.5)[: len(x)], k.glide(np.pad(x, (0, SR)), 0, -7, 1.5)[: len(x)]; e = env(1.2, (0, .5), (.1, 1), (.8, .8), (1.2, 0))
    put(s, radio(fit(up, 1.2)) * e, 0, -1); put(s, radio(fit(dn, 1.2), 200, 1800) * e, 0, 0); put(s, radio(R(r, "knife_hit_small_04", -9, .15)), .5, -3); return s


@snd("ab_cloud", "E", "disintegrate")
def f(r):
    s = buf(2.4); g = env(2.4, (0, .5), (.12, 1), (1.4, .9), (2.4, .2)); x = np.concatenate([on(k.raw("knife_cutting_metal_02_loop"))] * 5); x = k.pitched(x, -9)[: len(s)]; saw = np.clip(.5 + .7 * osc(np.full(len(s), 3.4)), .05, 1)
    put(s, pd.band(fit(x, 2.4), 200, 4500) * saw * g, 0, -1)
    for t in (.05, .6, 1.15): put(s, k.fade(R(r, "metal_scrape_deep_grind_squeak_*", 1, .7, 100, 4500, start=False), .04, .15), t, -1)
    put(s, R(r, "HeavyMetalObj_Collapse_3", 0, .9), 1.5, 0); put(s, R(r, "metal_sheet_impacts_*", -4, .8), 1.5, -1); return s


@snd("ab_cloud", "E", "settle")
def f(r):
    s = buf(3.); x = k.stretched(on(k.raw("hydraulic_strut_air_gas_shock_door_01")), 1.7, .1, r); put(s, R(r, "metal_tin_impacts_soft_*", -4, .3), 0, -5); put(s, fit(tract(x, np.geomspace(2600, 700, len(x)), .6), 1.7) * env(1.7, (0, .6), (.1, 1), (1.7, 0)), 0, 0)      # a valve is opened
    for t in np.sort(r.uniform(.7, 2.6, 13)): f = r.choice((880, 1040, 1230, 1510)) * r.uniform(.98, 1.02); put(s, ring_modes(f, .5, r, .07, (1, 2.4, 4.1), .45), t, r.uniform(-12, -5) - 1.5 * t); put(s, R(r, "metal_tin_impacts_soft_*", 7, .05), t, -16)              # cups on their hooks
    return s


@snd("ab_cloud", "E", "drop")
def f(r):
    s = buf(.9); put(s, R(r, "metal_tin_impacts_deep_*", -1, .3), 0, 0); put(s, R(r, "bullet_impact_metal_heavy_*", 0, .25), 0, -2); put(s, R(r, "metal_tin_impacts_soft_*", -2, .25), .09, -3)
    x = R(r, "bullet_flyby_slow_0[12]", -7, .6, 200, 4000, start=False); put(s, k.fade(k.glide(x, 3, -6), .06, .2), .16, -3); return s


@snd("ab_cloud", "E", "land")
def f(r):
    s = buf(.6); put(s, R(r, "metal_tin_impacts_wobble_bend_0[2346]", 1, .4), 0, 0); put(s, R(r, "footstep_concrete_slide_0[127]", -2, .2), 0, -1)
    for t, a in ((.17, -6), (.27, -9), (.34, -12), (.39, -14)): put(s, R(r, "metal_tin_impacts_soft_*", 4, .12), t, a)                                                                    # a helmet that rocks to rest
    return s
