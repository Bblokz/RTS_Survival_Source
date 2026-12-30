"""Rows ab_attack, ab_ground."""
from dir_4_core import *

# ============================================================ ATTACK
say("ab_attack", "A", "Raw muscle", "Tearing skin, wet flapping hairs, a gallop of heavy flesh and a body that slams into steel.", "flesh, tearing, mud, leather, falling metal")
say("ab_attack", "B", "Black glass", "Traps, spikes and plates of thick glass: they snap shut, sing under tension, chatter at speed and break on armour.", "struck and rubbed glass, breaking ice, stone, metal")
say("ab_attack", "D", "Sea beast", "Jaws that clap shut under water, an enormous breath drawn in, a roar that rolls on and a deep blow that pushes the air away.", "breath, growl, deep booms, groaning hull")
say("ab_attack", "E", "Machines it ate", "A bear trap, a mad fan, a rivet hammer, a starter motor and a steam engine at full speed that derails.", "steel hits, engines, steam puffs, train horn, falling metal")


@snd("ab_attack", "A", "ambush")
def f(r):
    s = buf(.7); put(s, R(r, "bullet_impact_body_flesh_*", -2, .3), 0, 0); put(s, pd.tear(r, .42, 300, 400, 2800), 0, 0); put(s, R(r, "S_SmallArms_Impact_Flesh*", -3, .4, 60, 2500), 0, -1)
    put(s, k.glide(R(r, "footstep_mud_walk_*", -4, .5, 120, 2500), 7, -5), .1, -2); return s                 # skin rips, then it sucks shut


def flutter(r, s, rate, body, g): return lay(buf(s), r, regular(rate), body, g, False, 20, .3)


@snd("ab_attack", "A", "cilia")
def f(r):
    s = buf(3); g = env(3, (0, .4), (.12, 1), (1.9, .85), (3, 0)); rate = env(3, (0, 11), (.4, 23), (2, 21), (3, 9))
    put(s, flutter(r, 3, rate, lambda q: R(q, "footstep_mud_run_*|water_splash_small_item_*|footstep_water_land_*", q.uniform(-6, 0), .09, 150, 4500), g), 0, 0)
    x = np.concatenate([R(r, "footstep_water_splash_heavy_wading_*", -4, start=False) for _ in range(5)]); x = fit(x, 3); put(s, tract(x, 500 + 700 * g, .8) * g, 0, -5); return s


@snd("ab_attack", "A", "punch")
def f(r):
    s = buf(1.); put(s, R(r, "bullet_impact_body_flesh_*", -5, .4), 0, 0); put(s, R(r, "metal_drum_impact_thud_*", -4, .5, 60, 2500), 0, 0); put(s, R(r, "S_SmallCaliber_ImpactFlesh_*", -1, .6, 80, 3000), 0, -1)
    x = R(r, "footstep_mud_walk_*", -5, .7, 100, 2600, start=False); x = fit(k.glide(k.stretched(x, 1.6, .08, r), -6, 7), .7) * rise(.7, .7); put(s, x, .2, -1); return s   # pulls its tail out again


@snd("ab_attack", "A", "windup")
def f(r):
    s = buf(.8)                                                                                     # paws the ground: heavy stamps with nothing between them, then the muscle locks
    for t, a in ((0, -5), (.27, -3), (.49, -1), (.66, 0)): put(s, R(r, "footstep_mud_land_*", -6, .12, 45, 2200), t, a); put(s, R(r, "bullet_impact_body_thump_*", -6, .12), t, a - 1)
    x = R(r, "bow_crossbow_arrow_draw_stretch1_*|foley_leather_stretch_couch_chair_1*", 2, .1, 300, 5000, start=False); put(s, fit(k.seconds(x, .11, r), .11), .69, 0); return s


@snd("ab_attack", "A", "rush")
def f(r):
    s = buf(3)
    for i in range(6):                                                                              # a gallop: three beats and a gap
        for d, a in ((0, -3), (.11, -2), (.23, 0)): put(s, R(r, "footstep_mud_land_*", -5, .3), .06 + .5 * i + d, a, True); put(s, R(r, "bullet_impact_body_thump_*", -4, .2), .06 + .5 * i + d, a - 3, True)
        n = int(.2 * SR); put(s, breath(r, .2, np.geomspace(1100, 600, n), np.hanning(n), .5, 1.), .06 + .5 * i + .3, -4, True)
    x = np.concatenate([R(r, "footstep_mud_run_*", -4, .5, start=False) for _ in range(10)]); put(s, k.seamless(x, 3, .3), 0, -9, True); return s


@snd("ab_attack", "A", "impact")
def f(r):
    s = buf(2.); put(s, R(r, "footstep_mud_land_*", -9, .8, 40, 2500), 0, 1); put(s, R(r, "S_SmallCaliber_ImpactFlesh_*", -5, .9, 50, 2500), 0, 0); put(s, R(r, "metal_drum_impact_thud_*", -7, .5, 60, 1500), 0, -1); put(s, R(r, "bone_break_neck_snap_crack_02", -7, .25, 150, 3500), .01, -5)
    x = np.concatenate([R(r, "foley_leather_stretch_couch_chair_1*", -10, .5, 90, 1800, start=False) for _ in range(4)]); put(s, k.fade(fit(k.glide(x, -4, 4), .95), .1, .1), .2, -4)                                                      # muscle lifts it over
    put(s, R(r, "footstep_mud_land_*", -8, .7, 40, 2000), 1.2, 0); put(s, R(r, "metal_drum_impact_thud_*", -9, .7, 40, 1200), 1.2, -1); put(s, k.glide(R(r, "footstep_water_splash_heavy_wading_*", -8, .6, 80, 1800), 2, -5), 1.24, -5); return s


@snd("ab_attack", "B", "ambush")
def f(r):
    s = buf(.7); put(s, ring_modes(520, .5, r, .06, (1, 1.58, 2.24, 3.4, 4.9), .75), 0, 0); put(s, ring_modes(690, .5, r, .05, (1, 1.58, 2.24, 3.4), .75), .03, 0); put(s, R(r, "footstep_ice_crunchy_land_*", 4, .08, 300), 0, -3)
    put(s, shards(r, .6, 50, 1100, 4200, 1.4, .045), .04, -3); return s                       # two plates clap together


@snd("ab_attack", "B", "cilia")
def f(r):
    s = buf(3); g = env(3, (0, .4), (.1, 1), (1.9, .8), (3, 0)); w = g * (.35 + .65 * np.abs(np.sin(np.pi * np.cumsum(env(3, (0, 9), (.5, 15), (3, 6))) / SR)))
    put(s, tract(cloud(r, 3, 420 * w, ding(1000, 3300, .006), w, False, 40), 1200 + 1600 * w, 1.), 0, 0)                                                                    # glass hairs brush over stone
    x = np.concatenate([R(r, "footstep_ice_crunchy_land_*|footstep_concrete_slide_*", -2, start=False) for _ in range(9)]); put(s, grains(x, r, 3, .05, 70, 1, (-3, 3)) * w, 0, -4); return s


@snd("ab_attack", "B", "punch")
def f(r):
    s = buf(1.); put(s, ring_modes(205, .5, r, .05, (1, 1.58, 2.24, 3.4, 4.9), .85), 0, 1); put(s, R(r, "bullet_impact_rock_*", -5, .15), 0, 0); put(s, pd.close(r, 120, 60, .05, 1.), 0, -2)            # the spike goes in and sticks
    for t, a in zip(.14 + .36 * (1 - np.geomspace(1, .06, 9)), np.linspace(-16, -5, 9)): put(s, R(r, "footstep_ice_crunchy_land_*", 6, .03, 600, 7000), t, a)                                    # it creaks
    put(s, ring_modes(560, .45, r, .06, (1, 1.58, 2.24, 3.4), .8), .5, -1); put(s, R(r, "footstep_ice_crunchy_land_*", 2, .12), .5, -2); put(s, shards(r, .48, 60, 1000, 4400, 1.4, .05), .5, -1); return s   # and breaks off


@snd("ab_attack", "B", "windup")
def f(r):
    s = buf(.8); n = int(.8 * SR); f = np.geomspace(155, 430, n); put(s, bowed(f, .8, r, (1, 1.58, 2.24, 3.4, 4.9), .9) * np.clip(.6 + .6 * osc(np.linspace(14, 60, n)), 0, 1.2) * rise(.8, .9), 0, 0)
    for t in .8 * (1 - np.geomspace(1, .03, 12)): put(s, glass(r, 280, 620, .02), t, -10 + 10 * t)                                                                             # the plates tighten
    put(s, tract(white(r, .8), f * 4, .3) * rise(.8, 1.5), 0, -6); return s


@snd("ab_attack", "B", "rush")
def f(r):
    s = buf(3); w = .5 + .5 * wave(3, 9, .7)
    put(s, lay(buf(3), r, regular(np.full(3 * SR, 27.), True), lambda g: glass(g, 240, 640, .018), w, True, 24, .5), 0, 0, True)
    x = grains(np.concatenate([R(r, "footstep_concrete_slide_*|S_KU_Crush_Rock_*", -4, start=False) for _ in range(6)]), r, 3, .06, 90, 1, (-4, 2), True); put(s, tract(x, 900, .9, True) * w, 0, -3, True)     # stone under the plates
    for i in range(9): put(s, R(r, "metal_drum_impact_thud_*", -5, .2, 60, 800), .05 + i / 3, -6, True)
    return s


@snd("ab_attack", "B", "impact")
def f(r):
    s = buf(2.); put(s, ring_modes(172, 1., r, .17, (1, 1.58, 2.24, 3.4, 4.9, 6.6), .85), 0, 2); put(s, R(r, "footstep_ice_crunchy_land_*", -4, .3), 0, 0); put(s, R(r, "bullet_impact_metal_heavy_*", -5, .3), 0, -2)
    put(s, shards(r, 1.15, 100, 700, 4200, 1.5, .06), .02, -1); put(s, ring_modes(118, .7, r, .16, (1, 2.76, 5.4, 8.93), .75, .012), 1.2, 1); put(s, R(r, "metal_drum_impact_thud_*", -6, .4), 1.2, -1); put(s, shards(r, .6, 40, 900, 4200, 1.6, .05), 1.22, -4); return s


@snd("ab_attack", "D", "ambush")
def f(r):
    s = buf(.7); put(s, pd.close(r, 170, 70, .07, 1.), 0, 0); put(s, knock(r, 240, .03), 0, -1); put(s, R(r, "footstep_water_land_*", -6, .3, 100, 3000), .002, -3)
    n = int(.5 * SR); put(s, breath(r, .5, np.geomspace(1100, 260, n), env(.5, (0, 0), (.03, 1), (.5, 0)), .4, 1.), .06, -2); return space(s, r, .3, .25, 80, 1400)


@snd("ab_attack", "D", "cilia")
def f(r):
    s = buf(3); g = env(3, (0, .5), (.1, 1), (1.8, .8), (3, 0)); rate = env(3, (0, 5), (.5, 8.5), (3, 3.5))
    put(s, flutter(r, 3, rate, lambda q: tract(white(q, .15), np.geomspace(q.uniform(420, 560), 280, int(.15 * SR)), .9) * np.hanning(int(.15 * SR)) ** .7, g), 0, 0)                 # one large fin
    put(s, tract(white(r, 3), 350 + 900 * g, .6) * g, 0, -5); put(s, purr(r, 3, 24 * g + 6, g, 100, 900), 0, -8); return space(s, r, .3, .2, 80, 1500)


@snd("ab_attack", "D", "punch")
def f(r):
    s = buf(1.); put(s, pd.close(r, 130, 52, .16, 1.), 0, 0); put(s, on(k.raw("cinematic_deep_boom_impact_01"))[: int(.95 * SR)], 0, -2); put(s, R(r, "metal_drum_impact_thud_*", -8, .8, 60, 1800), 0, -3)
    put(s, k.fade(pd.band(k.raw("metal_low_creaking_ship_structure_03"), 100, 1800)[: int(.8 * SR)], .1, .2), .15, -6); return space(s, r, .6, .35, 60, 1200)


@snd("ab_attack", "D", "windup")
def f(r):
    s = buf(.8); n = int(.8 * SR); put(s, breath(r, .8, np.geomspace(260, 1500, n), rise(.8, .7) * .9 + .1, .45, .8), 0, 0); put(s, purr(r, .8, np.linspace(14, 40, n), rise(.8, 1.2), 100, 1100), 0, -3); return s                         # everything is breathed in


@snd("ab_attack", "D", "rush")
def f(r):
    s = buf(3); w = .45 + .55 * wave(3, 6, .8); x = throat(np.full(3 * SR, 58.), 3, r, ((420, 900, 2000), (560, 1100, 2300), (420, 900, 2000)), .9, .7); x = seam(x, 40)
    put(s, x * w, 0, -2, True); put(s, tract(white(r, 3), 300 + 500 * w, .7, True) * w, 0, 0, True)
    for i in range(6): put(s, pd.close(r, 105, 56, .07, 1.), .05 + .5 * i, -2, True)
    return s


@snd("ab_attack", "D", "impact")
def f(r):
    s = buf(2.); put(s, pd.close(r, 120, 44, .22, 1.), 0, 0); put(s, on(k.raw("explosion_deep_low_1"))[: int(1.1 * SR)] * np.exp(-tt(1.1) / .3), 0, 0); put(s, R(r, "metal_drum_impact_thud_*", -9, 1.), 0, -2)
    put(s, k.fade(R(r, "metal_low_creaking_ship_structure_0[89]|metal_low_creaking_ship_structure_1*", 4, .95, 120, 2200, start=False), .15, .15), .22, -4)
    put(s, pd.close(r, 100, 48, .18, 1.), 1.2, -1); put(s, R(r, "metal_drum_impact_thud_*", -7, .7), 1.2, -3); n = int(.6 * SR); put(s, breath(r, .6, np.geomspace(800, 250, n), env(.6, (0, 0), (.05, 1), (.6, 0))), 1.3, -8); return space(s, r, .6, .25, 60, 1500)


@snd("ab_attack", "E", "ambush")
def f(r):
    s = buf(.7); put(s, R(r, "metal_sheet_impacts_*", 5, .25), 0, 0); put(s, R(r, "bullet_impact_metal_heavy_*", 1, .3), .02, 0); put(s, R(r, "knife_hit_small_04", -5, .15, 300, 7000), 0, -2)
    put(s, ring_modes(310, .6, r, .1, (1, 2.76, 5.4, 8.93), .7, .02) * (1 + .5 * osc(np.full(int(.6 * SR), 31.))), .02, -5)                                                       # the spring shivers
    for t in (.25, .32, .4, .5): put(s, R(r, "metal_tin_impacts_soft_*", 4, .1), t, -9)
    return s


@snd("ab_attack", "E", "cilia")
def f(r):
    s = buf(3); g = env(3, (0, .5), (.15, 1), (2, .85), (3, 0)); rate = env(3, (0, 12), (.6, 34), (1.9, 32), (3, 10))
    put(s, flutter(r, 3, rate, lambda q: R(q, "metal_tin_impacts_soft_*|foley_object_push_pull_move_*", -2, .035, 250, 3500), g), 0, 0)                                          # a fan with rags in its blades
    x = k.raw("engine_generator_loop_03"); x = k.pitched(x[: int(3.2 * SR)], 1)[: int(3 * SR)]; x = fit(x, 3); w = 2 ** (np.log2(rate / 32) * 1.); put(s, np.interp(np.cumsum(w) % (len(x) - 2), np.arange(len(x)), x) * g, 0, -6)
    put(s, tract(white(r, 3), 900 * w, .6) * g, 0, -7); return s


@snd("ab_attack", "E", "punch")
def f(r):
    s = buf(1.); put(s, R(r, "bullet_impact_metal_heavy_*", -9, .5), 0, 1); put(s, R(r, "metal_drum_impact_thud_*", -1, .4), 0, 1); put(s, R(r, "metal_tin_impacts_deep_*", -3, .2), 0, 0)
    for i in range(5): put(s, R(r, "metal_tin_impacts_deep_*", 3, .06), .13 + .055 * i, -5 - i); put(s, R(r, "bullet_impact_metal_heavy_*", 0, .045), .13 + .055 * i, -8 - i)                       # a rivet hammer: one blow goes through, five rattle after it
    x = R(r, "hydraulic_strut_air_gas_shock_door_*", -9, .7, 200, 4500, start=False)[int(.15 * SR):]; put(s, x, .42, -5); return s


@snd("ab_attack", "E", "windup")
def f(r):
    s = buf(.8); T = regular(env(.8, (0, 8), (.45, 15), (.8, 40)))
    for t in T: put(s, R(r, "metal_tin_impacts_deep_*|chair_frame_metal_creak_squeak_01", -2 + 6 * t, .09), t, -7 + 7 * t)                                                         # the starter turns, it catches
    x = k.raw("S_Engine_GasHeavy_2"); x = k.glide(pd.band(x, 90, 4000)[: int(1.6 * SR)], -7, 9); put(s, fit(x, .8) * rise(.8, 1.2), 0, -1); return s


@snd("ab_attack", "E", "rush")
def f(r):
    s = buf(3)
    for i in range(18):                                                                             # steam engine at full speed, every third blow heavy
        t = .03 + i / 6; a = (0, -4, -4)[i % 3]; put(s, tract(white(r, .14), np.geomspace(1500, 700, int(.14 * SR)), .8) * env(.14, (0, 0), (.01, 1), (.14, 0)), t, a, True)
        if i % 3 == 1: put(s, R(r, "metal_tin_impacts_deep_*", 1, .15), t, -4, True); put(s, R(r, "metal_drum_impact_thud_*", 0, .12, 80, 3000), t + .08, -6, True)
    x = np.concatenate([R(r, "metal_scrape_deep_grind_squeak_*", 0, start=False) for _ in range(5)]); put(s, k.seamless(x, 3, .3), 0, -8, True); return s


@snd("ab_attack", "E", "impact")
def f(r):
    s = buf(2.); put(s, R(r, "metal_drum_impact_thud_*", -3, .8), 0, 0); put(s, R(r, "metal_sheet_impacts_*", -5, 1.), 0, 1); put(s, R(r, "MetalDebrisCollapse_*", -4, 1.1, 120, 6000), .02, -3); put(s, R(r, "bullet_impact_metal_heavy_*", -5, .5), 0, 0)
    h = fit(k.glide(k.raw("train_horn_02"), -6, -15), .9) * env(.9, (0, .3), (.1, 1), (.9, 0)); put(s, crush(pd.unit(h), 2), .12, -5)
    put(s, R(r, "HeavyMetalObj_Collapse_3", -2, .75), 1.2, 0); put(s, R(r, "metal_sheet_impacts_*", -7, .7), 1.2, -1); return s


# ============================================================ GROUND
say("ab_ground", "A", "Gut and soil", "Mud that is chewed, squeezed and thrown; roots that push in with a creak and pull out with a suck.", "mud, bones, leather, flesh, stone")
say("ab_ground", "B", "Glass roots", "Glass grows and grinds through stone: it crackles going in, snaps coming out, and bursts out of the ground in splinters.", "ice, struck and rubbed glass, stone, scraped steel")
say("ab_ground", "D", "Below", "A giant moves under the street: a rising growl, one breath that throws the earth up, slow blood in a pipe, long groans of effort.", "growl, breath, deep boom, distant hull")
say("ab_ground", "E", "Building site", "Road drill, sewing machine, hand winch, nails and a tin under pressure, worked by something that never saw a human do it; a church bell lands with the rubble.", "engine, metal, old wood, compressed air, a bell")
M = "footstep_mud_walk_*|footstep_mud_run_*"


@snd("ab_ground", "A", "undermine")
def f(r):
    s = buf(1.8); q = rise(1.8); g = np.clip(.5 + .6 * np.sin(TAU * np.cumsum(env(1.8, (0, 2.2), (1.8, 5.5))) / SR - 1.2), .06, 1)       # swallows its way up: suck, push, suck, push
    x = np.concatenate([R(r, "footstep_mud_walk_*", -8, .6, start=False) for _ in range(7)]); x = fit(k.glide(k.stretched(x, 1.3, .1, r), -5, 4), 1.8); put(s, tract(x, 330 + 800 * g * (.4 + q), .7) * g * (.2 + q), 0, 0)
    y = np.concatenate([R(r, "foley_leather_stretch_couch_chair_1*", -9, .6, start=False) for _ in range(6)]); put(s, fit(k.glide(y, -4, 5), 1.8) * q ** 1.5, 0, -3)
    put(s, cloud(r, 1.8, 4 + 16 * q, lambda b: pd.blup(b, b.uniform(150, 380), 1), q), 0, -5); put(s, pd.noise(r, len(s), 60, 300) * q ** 2, 0, -5); return s


@snd("ab_ground", "A", "erupt")
def f(r):
    s = buf(2.); put(s, R(r, "footstep_mud_land_*", -10, 1., 35, 1800), 0, 1); put(s, R(r, "S_SmallCaliber_ImpactFlesh_*", -5, 1., 50, 2200), 0, 0); put(s, pd.tear(r, .35, 200, 350, 2400), 0, -6)
    x = np.concatenate([R(r, "water_splash_object_body_*", -7, .9, 60, 2200) for _ in range(2)]); x = fit(k.glide(x, 4, -7), 1.5); put(s, tract(x, env(1.5, (0, 420), (.25, 1100), (1.5, 260)), .7) * env(1.5, (0, .5), (.2, 1), (1.5, 0)), .05, 0)        # a column of mud goes up and falls back
    for t in np.sort(r.uniform(.8, 1.75, 9)): put(s, R(r, "bullet_impact_mud_*", r.uniform(-9, -3), .25, 80, 2500), t, r.uniform(-10, -4))
    return s


@snd("ab_ground", "A", "root")
def f(r):
    s = buf(1.6)
    for t, a in ((.02, -4), (.3, -3), (.55, -2), (.78, -1), (1.02, 0)): put(s, R(r, "S_KU_Crush_Stump_*|bone_break_neck_snap_crack_02", -7, .25, 100, 4000), t, a - 2); put(s, R(r, "footstep_mud_walk_*", -6, .3), t + .04, a - 3)
    x = np.concatenate([R(r, "bow_crossbow_arrow_draw_stretch1_*", -8, .7, 150, 3000, start=False) for _ in range(5)]); put(s, fit(k.glide(x, 2, -5), 1.15) * np.hanning(int(round(1.15 * SR))) ** .5, 0, -2)
    put(s, R(r, "bullet_impact_body_thump_*", -9, .5), 1.1, 0); return s


@snd("ab_ground", "A", "unroot")
def f(r):
    s = buf(1.4); x = np.concatenate([R(r, M, -9, .5, 80, 1700, start=False) for _ in range(4)]); x = fit(k.glide(k.stretched(x, 1.3, .1, r), -5, 8), .8) * rise(.8, .7); put(s, tract(x, np.geomspace(260, 1000, len(x)), .6), 0, 0)
    put(s, k.glide(R(r, "footstep_mud_land_*", -5, .5, 60, 2200), -4, 7), .78, 1); put(s, R(r, "bullet_impact_body_flesh_*", -6, .3, 60, 2000), .78, 0)                       # pop
    put(s, k.glide(R(r, "footstep_water_splash_heavy_wading_*", -8, .5, 80, 1500), 0, -5), .9, -5); return s


@snd("ab_ground", "A", "hatchpod")
def f(r):
    s = buf(1.5); put(s, R(r, "water_splash_object_body_*", -5, .6, 60, 3000), 0, 0); put(s, R(r, "bullet_impact_body_flesh_*", -4, .4), 0, 0); put(s, pd.tear(r, .3, 220, 400, 3000), .02, -4)
    for t, p in ((.52, -4), (.92, -1)): x = k.stretched(R(r, "footstep_mud_walk_*", p, .3, 120, 2600, start=False), 1.4, .07, r); put(s, k.fade(k.glide(x, -4, 7), .05, .05), t, -2)     # one, two of them slip out
    return s


@snd("ab_ground", "A", "artery")
def f(r):
    s = buf(6)
    for i in range(3):                                                                              # a long squeeze runs along the tube, then it fills
        t = .1 + 2 * i; x = np.concatenate([R(r, "footstep_mud_walk_*", -9, .6, 70, 1900, start=False) for _ in range(3)]); x = fit(k.stretched(x, 1.2, .11, r), 1.3); n = len(x); put(s, tract(x, np.geomspace(260, 900, n), .5) * np.hanning(n) ** .6, t, 0, True)
        put(s, R(r, "bullet_impact_body_thump_*", -9, .5), t + 1.25, -4, True); y = R(r, "footstep_water_splash_heavy_wading_*", -10, .7, 80, 1300); put(s, k.fade(k.glide(y, 2, -5), .05, .3), t + 1.25, -3, True)
    floor(s, r, -34, 100, 700); return s


@snd("ab_ground", "A", "haul")
def f(r):
    s = buf(6)
    for i in range(3):                                                                              # pull, hold, pull
        t = .1 + 2 * i; x = np.concatenate([R(r, "foley_leather_stretch_couch_chair_1*|bow_crossbow_arrow_draw_stretch1_*", -9, .7, 120, 3000, start=False) for _ in range(4)]); put(s, k.fade(fit(k.glide(x, -3, 4), 1.2), .1, .15), t, 0, True)
        put(s, k.fade(k.seconds(R(r, "metal_scrape_deep_grind_squeak_*", -4, start=False), 1., r), .15, .2), t + .35, -5, True); put(s, R(r, "footstep_mud_land_*", -6, .5), t + 1.3, -3, True)
        n = int(.45 * SR); put(s, breath(r, .45, np.geomspace(700, 380, n), np.hanning(n), .4, 1.), t + 1.4, -7, True)
    floor(s, r, -40); return s


@snd("ab_ground", "B", "undermine")
def f(r):
    s = buf(1.8); n = len(s); q = rise(1.8); x = grains(np.concatenate([R(r, "footstep_concrete_slide_*|S_KU_Crush_Rock_*", -4, start=False) for _ in range(8)]), r, 1.8, .06, 110, 1, (-5, 2))
    w = np.clip(.5 + .6 * np.sin(TAU * np.cumsum(np.linspace(3, 13, n)) / SR), .08, 1); put(s, tract(x, np.geomspace(350, 1500, n), .8) * w * (.15 + q ** 1.3), 0, 0)
    put(s, bowed(np.geomspace(88, 205, n), 1.8, r, (1, 1.58, 2.24, 3.4, 4.9, 7.1), 1.) * w * q ** 1.2, 0, -2); return s


@snd("ab_ground", "B", "erupt")
def f(r):
    s = buf(2.); put(s, ring_modes(148, 1.2, r, .15, (1, 1.58, 2.24, 3.4, 4.9, 6.6), .85), 0, 0); put(s, R(r, "footstep_ice_crunchy_land_*", -8, .8), 0, 0); put(s, R(r, "S_KU_Crush_Rock_*", -7, .8), 0, -1); put(s, on(k.raw("footstep_ice_crack_spilt_01_short"))[: int(.8 * SR)], 0, -3)
    put(s, shards(r, 1.7, 110, 800, 4600, 1.5, .05), .04, -3); return space(s, r, .4, .12, 100, 3000)


@snd("ab_ground", "B", "root")
def f(r):
    s = buf(1.6); g = env(1.6, (0, .3), (.9, 1), (1.15, .9), (1.35, .15), (1.6, 0)); put(s, cloud(r, 1.6, 85 * g, lambda q: R(q, "footstep_ice_crunchy_land_*", q.uniform(0, 8), .04, 300, 6000), g), 0, 0)
    put(s, bowed(np.geomspace(330, 175, int(1.2 * SR)), 1.2, r, (1, 1.58, 2.24, 3.4), 1.) * np.hanning(int(1.2 * SR)) ** .6, 0, -4)
    for t, f in ((.25, 520), (.6, 390), (1.1, 235)): put(s, glass(r, f, f * 1.04, .06), t, -4 + 3.5 * t)
    return s


@snd("ab_ground", "B", "unroot")
def f(r):
    s = buf(1.4); n = int(.7 * SR); put(s, bowed(np.geomspace(150, 330, n), .7, r, (1, 1.58, 2.24, 3.4), 1.) * rise(.7, .7), 0, -1)              # the strain, then one clean break
    put(s, ring_modes(330, .7, r, .15, (1, 1.58, 2.24, 3.4, 4.9), .8), .68, 1); put(s, R(r, "footstep_ice_crunchy_land_*", 0, .15), .68, -1)
    put(s, shards(r, .65, 60, 1100, 4200, 1.3, .06), .7, -3); return s


@snd("ab_ground", "B", "hatchpod")
def f(r):
    s = buf(1.5); put(s, ring_modes(610, .5, r, .05, (1, 2.32, 4.25, 6.6), .7), 0, 0); put(s, R(r, "footstep_ice_crunchy_land_*", 3, .15), 0, 0); put(s, R(r, "water_splash_small_item_*", -5, .4), .01, -3); put(s, shards(r, .8, 50, 1200, 4600, 1.8, .035), .01, -5)
    for t in (.55, .63, .78, .86, .93, 1.08, 1.17, 1.29): put(s, glass(r, 800, 1900, .02), t, r.uniform(-11, -7))                                                                 # glass feet
    return s


@snd("ab_ground", "B", "artery")
def f(r):
    s = buf(6); w = np.clip(.5 + .7 * smooth(r, 6 * SR, .5, 2.2), .1, 1)                          # the tube freezes solid as it is laid
    put(s, cloud(r, 6, 32 * w, lambda q: R(q, "footstep_ice_crunchy_land_*", q.uniform(3, 9), .035, 350, 5000), w, True), 0, 0, True); put(s, cloud(r, 6, 7 * w, ding(600, 1700, .035), None, True), 0, -4, True)
    for i in range(8): n = int(.12 * SR); q = np.arange(n) / n; f = r.uniform(230, 420); put(s, (osc(f * (1 + .5 * q)) + .5 * tract(r.normal(0, 1, n), 2.4 * f, .4)) * np.sin(np.pi * q), .2 + .75 * i, -7, True)
    floor(s, r, -34, 200, 1500); return s


@snd("ab_ground", "B", "haul")
def f(r):
    s = buf(6)
    for i in range(3):
        t = .1 + 2 * i; n = int(1.2 * SR); put(s, bowed(np.geomspace(140, 215, n), 1.2, r, (1, 1.58, 2.24, 3.4, 4.9), 1.) * np.clip(.4 + .8 * smooth(r, n, 8, 30), 0, 1) * np.hanning(n) ** .5, t, -1, True)              # a glass rope under load
        for d in np.cumsum(r.uniform(.06, .2, 7)): put(s, R(r, "footstep_ice_crunchy_land_*", 5, .05, 400, 6000), t + d, r.uniform(-8, -3), True)
        x = k.seconds(R(r, "knife_cutting_metal_01_loop|metal_scrape_deep_grind_squeak_*", -8, start=False), .9, r); put(s, k.fade(pd.band(x, 200, 3500), .2, .2), t + .4, -5, True); put(s, glass(r, 190, 240, .08), t + 1.35, -3, True)
    floor(s, r, -40); return s


@snd("ab_ground", "D", "undermine")
def f(r):
    s = buf(1.8); n = len(s); q = rise(1.8); put(s, purr(r, 1.8, np.geomspace(9, 44, n), .12 + q ** 1.3, 100, 1200, .016), 0, 0); x = throat(np.geomspace(34, 92, n), 1.8, r, ((300, 640, 1500), (520, 1000, 2100)), .8, .4); put(s, x * q ** 1.6, 0, -1)
    put(s, pd.noise(r, n, 45, 200) * q, 0, -4); return s


@snd("ab_ground", "D", "erupt")
def f(r):
    s = buf(2.); put(s, pd.close(r, 150, 50, .11, 1.), 0, 1); put(s, pd.band(on(k.raw("cinematic_deep_boom_impact_01")), 40, 700)[: int(.5 * SR)] * np.exp(-tt(.5) / .12), 0, 0)      # one blow from below
    n = int(1.75 * SR); d = n / SR; put(s, breath(r, d, env(d, (0, 230), (.75, 1350), (d, 380)), env(d, (0, 0), (.15, .15), (.7, 1), (.95, .9), (d, 0)), .5, .9), .14, 1)                 # then the breath under it swells and lifts the earth
    put(s, whale(1.4, [(0, 70), (.6, 175), (1.4, 66)], r, 8, .7, .7) * env(1.4, (0, 0), (.6, 1), (1.4, 0)), .25, -4); return space(s, r, .6, .15, 60, 1800)


@snd("ab_ground", "D", "root")
def f(r):
    s = buf(1.6); put(s, whale(1.2, [(0, 150), (1.2, 58)], r, 9, .72, .7) * env(1.2, (0, 0), (.15, 1), (1.2, .4)), 0, 0); n = int(1.1 * SR); put(s, breath(r, 1.1, np.geomspace(900, 280, n), env(1.1, (0, .2), (.2, 1), (1.1, .2)), .4, .8), 0, -4)
    put(s, pd.close(r, 95, 45, .16, 1.), 1.12, 0); put(s, R(r, "S_SmallStoneObj_Collapse_*", -3, .4, 100, 2500), 1.12, -8); return space(s, r, .5, .3, 60, 1200)


@snd("ab_ground", "D", "unroot")
def f(r):
    s = buf(1.4); put(s, whale(.7, [(0, 60), (.7, 178)], r, 9, .72, .8) * rise(.7, .5), 0, 0); put(s, pd.close(r, 140, 62, .1, 1.), .7, 0)
    n = int(.6 * SR); put(s, breath(r, .6, np.geomspace(1500, 420, n), env(.6, (0, 0), (.03, 1), (.6, 0)), .5, .6), .72, 0); return space(s, r, .4, .25, 60, 1500)


@snd("ab_ground", "D", "hatchpod")
def f(r):
    s = buf(1.5); put(s, pd.close(r, 210, 82, .08, 1.), 0, 0); n = int(.5 * SR); put(s, breath(r, .5, np.geomspace(1500, 350, n), env(.5, (0, 0), (.015, 1), (.5, 0)), .5, .8), 0, 0)
    for t, a, b in ((.55, 210, 330), (.88, 260, 400)): put(s, whale(.3, [(0, a), (.18, b), (.3, .8 * b)], r, 6, .55, .4) * np.hanning(int(.3 * SR)), t, -5)                           # two small ones call
    return space(s, r, .5, .35, 100, 1800)


@snd("ab_ground", "D", "artery")
def f(r):
    s = buf(6)
    for i in range(4):                                                                              # blood in a pipe: a strong rush and its echo
        for d, a, c, l in ((0, 0, 520, .5), (.42, -5, 340, .6)): n = int(l * SR); put(s, tract(white(r, l), np.geomspace(c, .5 * c, n), .5) * env(l, (0, 0), (.12, 1), (l, 0)) ** 1.3, .12 + 1.5 * i + d, a, True)
        put(s, pd.close(r, 84, 52, .08, 1.), .15 + 1.5 * i, -5, True)
    floor(s, r, -34, 100, 500); return space(s, r, .6, .35, 80, 1100, ring=True)


@snd("ab_ground", "D", "haul")
def f(r):
    s = buf(6)
    for i in range(2):                                                                              # long effort, out of breath
        t = .1 + 3 * i; x = throat(np.linspace(46, 62, int(1.6 * SR)), 1.6, r, ((300, 700, 1600), (430, 900, 1900), (320, 720, 1600)), .9, .5); put(s, k.fade(x, .3, .25), t, 0, True)
        n = int(.8 * SR); put(s, breath(r, .8, np.geomspace(950, 330, n), env(.8, (0, 0), (.1, 1), (.8, 0)), .45, .7), t + 1.65, -1, True)
        put(s, k.fade(R(r, "metal_low_creaking_ship_structure_0[389]", 3, 1.6, 100, 2000, start=False), .3, .3), t + .3, -4, True)
    floor(s, r, -36, 60, 500); return space(s, r, .5, .2, 70, 1300, ring=True)


@snd("ab_ground", "E", "undermine")
def f(r):
    s = buf(1.8); T = regular(env(1.8, (0, 7), (1.8, 27)))                                         # a road drill that finds its speed
    for t in T: put(s, R(r, "metal_tin_impacts_deep_*", -3 + 3 * t, .07), t, -9 + 5 * t); put(s, R(r, "bullet_impact_concrete_brick_*", -5, .06), t, -13 + 5 * t)
    x = k.raw("S_Engine_GasHeavy_2")[: int(2.7 * SR)]; put(s, fit(k.glide(pd.band(x, 90, 3500), -8, 6), 1.8) * rise(1.8, 1.1), 0, -3); return s


@snd("ab_ground", "E", "erupt")
def f(r):
    s = buf(2.); put(s, R(r, "metal_drum_impact_thud_*", -5, .3), 0, 1); put(s, R(r, "bullet_impact_concrete_brick_*", -6, .2), 0, 1); put(s, R(r, "metal_sheet_impacts_*", -2, .22), 0, 1)
    for t in (.3, .46, .6, .72, .83, .92): put(s, R(r, "metal_tin_impacts_soft_*|bullet_impact_concrete_brick_*", r.uniform(-1, 5), .1), t, -12 + 3 * t)                                          # it hangs in the air, bits tick down
    put(s, ring_modes(440, .97, r, .4, (.5, 1, 1.2, 1.5, 2.0, 2.7, 4.2), .8, .003), 1.02, 1); put(s, R(r, "metal_sheet_impacts_*", -5, .7), 1.02, 0); put(s, R(r, "S_KU_Crush_Rock_*", 0, .4), 1.02, -4)     # then the church bell lands
    return s


@snd("ab_ground", "E", "root")
def f(r):
    s = buf(1.6)
    for t, a in ((.0, -2), (.36, -1), (.72, 0), (1.08, 1)): put(s, R(r, "bullet_impact_wood_heavy_*", 1, .15), t, a); put(s, R(r, "bullet_impact_metal_heavy_*", -3, .3), t, a - 4)     # nails are hammered in
    for t in (.12, .48, .84): put(s, k.fade(R(r, "door_old_wooden_squeak_*", -7, .22, 200, 3000, start=False), .03, .05), t, -5)
    put(s, R(r, "metal_tin_impacts_soft_*", -5, .35), 1.16, -7); return s


@snd("ab_ground", "E", "unroot")
def f(r):
    s = buf(1.4)
    for t, p, d in ((0, -6, .26), (.3, -3, .22), (.55, 0, .2)): put(s, k.glide(k.fade(R(r, "door_old_wooden_squeak_*|door_A_creak_*", p, d, 250, 4000, start=False), .02, .02), -2, 4), t, -2 + 3 * t)          # nails come out of old wood
    put(s, R(r, "S_KU_Crush_FenceWood_*", -2, .4), .78, 0); put(s, R(r, "metal_tin_impacts_wobble_bend_*", 0, .4), .78, -3)
    for t in (1., 1.09, 1.15): put(s, R(r, "metal_tin_impacts_soft_*", 6, .12), t, -10)
    return s


@snd("ab_ground", "E", "hatchpod")
def f(r):
    s = buf(1.5); put(s, R(r, "metal_tin_impacts_deep_*", 2, .3), 0, 0); put(s, R(r, "metal_tin_impacts_wobble_bend_*", 3, .3), .01, -1)
    x = k.stretched(on(k.raw("gas_leak_short_burst_03")), 1.5, .08, r); put(s, fit(tract(x, np.geomspace(2600, 1100, len(x)), .7), .95) * env(.95, (0, 1), (.4, .7), (.95, 0)), .02, 0)       # a tin under pressure
    put(s, k.fade(k.glide(R(r, "door_old_wooden_squeak_*", -3, .45, 250, 4000, start=False), -3, 3), .04, .05), .7, -2); put(s, R(r, "metal_tin_impacts_soft_*", -3, .3), 1.16, -3); return s       # the lid bends open and drops


@snd("ab_ground", "E", "artery")
def f(r):
    s = buf(6); rate = 7 + 2.5 * np.sin(TAU * tt(6) * 2 / 6)                                          # a treadle sewing machine stitches the tube down
    g = .5 + .5 * rate / 9.5
    put(s, lay(buf(6), r, regular(rate, True), lambda q: R(q, "metal_tin_impacts_soft_*", q.uniform(-1, 1), .05, 300, 4500), g, True, 12, .25), 0, 0, True)
    put(s, lay(buf(6), r, (regular(rate, True) + .06) % 6, lambda q: knock(q, q.uniform(300, 380), .012), g, True, 12, .25), 0, -3, True)
    x = L("chair_frame_metal_creak_squeak_loop", 6, -6, 0, 200, 2200); put(s, x * g, 0, -9, True); floor(s, r, -40); return s


@snd("ab_ground", "E", "haul")
def f(r):
    s = buf(6)
    for i in range(16):                                                                             # ratchet of a hand winch, and the hull that will not come
        t = .08 + .375 * i; put(s, R(r, "metal_tin_impacts_soft_*|bullet_impact_metal_heavy_*", 1, .09, 300, 5000), t, -1 - 3 * (i % 2), True); put(s, ring_modes(640 * (1 + .01 * (i % 4)), .25, r, .035, (1, 2.76, 5.4), .5, .01), t, -5, True)
        if i % 4 == 3: x = R(r, "door_old_wooden_squeak_*|metal_low_creak_squeak_0[2357]", -2, .5, 250, 4000, start=False); put(s, k.fade(x, .06, .12), t + .06, 0, True)
    put(s, L("S_Engine_GasHeavy_1", 6, 3, 0, 90, 2500), 0, -13, True); return s