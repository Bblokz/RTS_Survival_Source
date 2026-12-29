"""The dangerous Purple Death: spines, cords, eaten ruins, swallowed vehicles, breath and calls.

    python pd_danger.py [Name ...]   ->  Saved/Paris/death2/sound/audio/S_PD_<Name>.wav + report.json + sheets

Layers of recordings that are in the project (pd_kit.RAW) and the synthesized flesh of pd_sounds.py. For every sound several
candidates are made from different random choices; score() keeps the best. Nobody listens here: all choices are by numbers.

What tells the four spines apart, also on a small speaker:
    Lancet  quick thin ticks that run together, high; then a burst of small stabs
    Tusk    three knocks from below, each harder and sooner, deep stone; then one great crack
    Scythe  one long creak that climbs, like a door; before a blow it stops: half a second of nothing
    Quill   a dry rattle that swells and hisses; it cuts off, then the volley
"""
import json
import os
import sys

import numpy as np

import pd_bands
import pd_kit as k
import pd_sounds as pd

SR = k.SR
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/sound/audio/"


# ---- flesh and stone, used by many -----------------------------------------------------------------------------------------
def wet(rng, length, count, low=-9.0, high=-2.0, early=1.0):
    """Mud, flesh and leather in little pieces; early > 1 puts most of them near the start."""
    s = np.zeros(int(length * SR))
    for _ in range(count):
        x = k.pick(rng, str(rng.choice(["bullet_impact_mud_*", "footstep_mud_run_*", "footstep_mud_walk_*", "bullet_impact_body_flesh_*"])))
        x = k.fade(k.pitched(x[: int(0.4 * SR)], rng.uniform(low, high)), 0.003, 0.05)
        pd.add(s, k.level(x, rng.uniform(-14, 0)), max(length - 0.3, 0.02) * rng.uniform() ** early, False)
    return s


def sucking(rng, length, start=-10.0, end=-2.0):
    """A wet mouthful of mud pulled apart: stretched mud with a gurgle in it."""
    x = k.seconds(np.concatenate([k.pick(rng, "footstep_mud_walk_*") for _ in range(3)]), length * 1.6, rng)
    x = k.glide(x, start, end)
    x = np.pad(x, (0, int(length * SR)))[: int(length * SR)]
    q = np.arange(len(x)) / len(x)
    x = x + 0.6 * np.abs(x).max() * pd.gurgle(rng, len(x), 180, 1500, 18) * np.sin(np.pi * q ** 0.8) ** 1.2
    return k.fade(x, 0.02, 0.08)


def leather(rng, length, start, end):
    """Hide under tension, the pitch climbs."""
    x = np.concatenate([k.pick(rng, "foley_leather_stretch_couch_chair_*") for _ in range(6)])
    x = k.glide(k.stretched(x, max(1.0, 2.2 * length * SR / len(x)), 0.07, rng), start, end)
    return k.fade(np.pad(x, (0, int(length * SR)))[: int(length * SR)], 0.01, 0.03)


def stone(rng, semitones):
    return k.pitched(k.pick(rng, str(rng.choice(["bullet_impact_rock_*", "bullet_impact_concrete_brick_*"]))), semitones)


def bone(rng, semitones):
    return k.pitched(k.pick(rng, "bone_break_neck_snap_crack_*"), semitones)


def soil(rng, length):
    """What reaches the ear from under the street: rumble with grit that jumps on top."""
    n = int(length * SR)
    s = k.level(pd.noise(rng, n, 32, 110), -8) + k.level(pd.noise(rng, n, 110, 420), -15)
    for _ in range(int(14 * length)):
        pd.add(s, k.level(pd.peel(rng, 1.0, 900, 3800), rng.uniform(-34, -22)), length * rng.uniform(), False)
    return s


def exactly(x, length):
    return np.pad(x, (0, int(round(length * SR))))[: int(round(length * SR))]


# ---- Lancet: many, thin, quick ---------------------------------------------------------------------------------------------
def lancet_warning(rng):
    length = 0.8
    s = 0.10 * soil(rng, length)
    at, gap = 0.0, 0.105
    while at < length - 0.03:                                   # claws under the paving, faster and faster, stillness between
        q = at / length
        tick = bone(rng, rng.uniform(6, 9) + 5 * q)
        pd.add(s, k.level(k.fade(pd.band(tick[: int(0.018 * SR)], 1500, 9000, 2), 0, 0.01), -12 + 8 * q), at, False)
        pd.add(s, k.level(stone(rng, 7 + 4 * q)[: int(0.025 * SR)], -15 + 8 * q), at, False)
        at += gap * rng.uniform(0.85, 1.1)
        gap = max(gap * 0.90, 0.034)
    q = np.linspace(0, 1, int(length * SR))
    s += exactly(k.level(pd.band(leather(rng, length, 5, 15), 900, 7000, 2) * q ** 3, -11), length)
    return s


def lancet_out(rng):
    s = np.zeros(int(0.85 * SR))
    for n, at in enumerate(np.sort(rng.uniform(0.012, 0.24, 5)) * np.array([0, 1, 1, 1, 1])):
        low = -3.0 * (n > 0)
        pd.add(s, k.level(k.pick(rng, "knife_hit_small_*"), -6 + low), at, False)
        pd.add(s, k.level(bone(rng, rng.uniform(1, 5)), -5 + low), at, False)
        pd.add(s, k.level(k.pitched(k.pick(rng, "whoosh_weapon_knife_swing_*"), rng.uniform(3, 8)), -9 + low), at, False)
        pd.add(s, k.level(stone(rng, rng.uniform(1, 4)), -8 + low), at + 0.004, False)
    pd.add(s, k.level(pd.thump(rng, 150, 80, 0.07, 1.0, 0.8), -8), 0.0, False)
    pd.add(s, k.level(wet(rng, 0.5, 6, -3, 4, 1.5), -9), 0.08, False)
    return s


def lancet_strike(rng):
    s = np.zeros(int(0.7 * SR))
    pd.add(s, k.level(k.pick(rng, "bullet_impact_body_flesh_*"), -3), 0.0, False)
    pd.add(s, k.level(k.pick(rng, "knife_hit_small_*"), -7), 0.0, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_body_thump_*"), -2), -5), 0.004, False)
    pd.add(s, k.level(bone(rng, rng.uniform(0, 3)), -8), 0.05, False)
    pd.add(s, k.level(sucking(rng, 0.32, -2, 7), -11), 0.18, False)     # it lets go again
    return s


# ---- Tusk: one, deep, three knocks -----------------------------------------------------------------------------------------
KNOCKS = ((0.0, -6.0), (0.98, -4.0), (1.78, -2.0))


def tusk_warning(rng):
    length = 2.5
    s = soil(rng, length) * np.linspace(0.2, 0.8, int(length * SR))
    for n, (at, db) in enumerate(KNOCKS):
        pd.add(s, k.level(pd.close(rng, 88, 46, 0.12, 1.0), db), at + 0.012, False)
        pd.add(s, k.level(pd.thump(rng, 84, 40, 0.13, 1.0, 0.3), db), at + 0.012, False)
        pd.add(s, k.level(stone(rng, -14 + 3 * n), db - 1), at + 0.012, False)
        pd.add(s, k.level(k.pitched(k.pick(rng, "metal_drum_impact_thud_*"), -5), db - 6), at + 0.012, False)
        for _ in range(3 + 4 * n):                                      # the paving jumps
            pd.add(s, k.level(stone(rng, rng.uniform(-3, 3))[: int(0.12 * SR)], db - 15), at + 0.03 + rng.gamma(1.5, 0.05), False)
    q = np.linspace(0, 1, int(length * SR))
    s += exactly(k.level(k.glide(k.pick(rng, "metal_low_creak_squeak_0[2357]"), -13, -7), -9), length) * q ** 1.4
    s += exactly(k.level(pd.creak(rng, length, (9, 60), pd.sinew(rng, 0.62)), -9), length) * q ** 1.2
    return s


def tusk_lead(rng):
    """The second before the knocks: the soil and the low creak of the warning, that only begin. The first knock covers its end."""
    length = 1.0
    q = np.linspace(0, 1, int(length * SR))
    s = 0.6 * soil(rng, length) * (0.3 + 0.7 * q)
    s += exactly(k.level(k.glide(k.pick(rng, "metal_low_creak_squeak_0[2357]"), -17, -13), -6), length) * np.sin(np.pi * q ** 0.8) ** 0.7
    s += exactly(k.level(pd.creak(rng, length, (5, 16), pd.sinew(rng, 0.62)), -8), length)
    return s


def tusk_out(rng):
    s = np.zeros(int(2.0 * SR))
    pd.add(s, k.level(k.raw("explosion_deep_low_1")[: int(1.6 * SR)], -7), 0.0, False)
    pd.add(s, k.level(pd.close(rng, 120, 44, 0.20, 1.0), -4), 0.0, False)
    for n, at in enumerate((0.0, 0.05, 0.13)):
        pd.add(s, k.level(stone(rng, rng.uniform(-13, -7)), -3 - 2 * n), at, False)
        pd.add(s, k.level(bone(rng, rng.uniform(-14, -8)), -3 - 2 * n), at + 0.01, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_wood_heavy_*"), -9), -4), 0.0, False)
    for _ in range(16):                                                  # broken paving comes down
        pd.add(s, k.level(stone(rng, rng.uniform(-7, 3)), rng.uniform(-24, -13)), 0.3 + rng.gamma(2, 0.17), False)
    pd.add(s, k.level(wet(rng, 0.9, 9, -11, -4, 1.4), -11), 0.18, False)
    return k.room(rng, s, 1.0, 0.25, 60, 2200, 0.20)


def tusk_strike(rng):
    """Bone into armour from below."""
    s = np.zeros(int(1.6 * SR))
    pd.add(s, k.level(k.pitched(k.pick(rng, "metal_drum_impact_thud_*"), -5), -2), 0.0, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_metal_heavy_*"), -11), -3), 0.0, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "metal_tin_impacts_deep_*"), -7), -6), 0.004, False)
    pd.add(s, k.level(bone(rng, -9), -5), 0.004, False)
    pd.add(s, k.level(k.fade(k.pitched(k.pick(rng, "metal_scrape_deep_grind_squeak_0[4567]"), -4)[: int(1.2 * SR)], 0, 0.8), -11), 0.16, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "metal_low_creak_squeak_*"), -5), -13), 0.35, False)
    return s


def tusk_hurt(rng):
    s = np.zeros(int(0.6 * SR))
    pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_wood_heavy_*"), -11), -3), 0.0, False)
    pd.add(s, k.level(bone(rng, -13), -6), 0.0, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "metal_drum_impact_thud_*"), 0)[: int(0.25 * SR)], -5), 0.0, False)
    pd.add(s, k.level(pd.close(rng, 150, 90, 0.05, 1.0), -4), 0.0, False)
    return pd.band(s, 60, 1500, 2)


def tusk_death(rng):
    s = np.zeros(int(2.6 * SR))
    for n, at in enumerate((0.0, 0.17, 0.42, 0.9)):
        pd.add(s, k.level(bone(rng, rng.uniform(-13, -8)), -3 - 2 * n), at, False)
        pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_wood_heavy_*"), rng.uniform(-11, -7)), -4 - 2 * n), at, False)
        pd.add(s, k.level(pd.close(rng, 100, 48, 0.12, 1.0), -7 - 2 * n), at, False)
    pd.add(s, k.level(pd.groan(rng, 1.9, 92, 40, 1.0), -9), 0.12, False)
    pd.add(s, k.level(wet(rng, 1.6, 12, -12, -5), -13), 0.5, False)
    return k.room(rng, s, 1.0, 0.25, 60, 2000, 0.16)


# ---- Scythe: long, creaking, silence before the blow -----------------------------------------------------------------------
def climbing_creak(rng, length, start, end, dark=1700):
    """One creak from low to high: a door, bent, over sinew that lets go in jerks."""
    door = k.pick(rng, "door_creak_long_0[23]")
    if end > start:
        door = door[::-1]                                                # the recorded doors sink; backwards they climb
    door = k.glide(k.stretched(door, max(1.0, 2.2 * length * SR / len(door)), 0.10, rng), start, end)
    door = pd.band(exactly(door, length), 170, dark, 2)
    f0 = 205 * 2 ** (start / 24)
    t = np.arange(int(length * SR)) / SR
    q = t / length
    f = f0 * 2 ** (((end - start) / 12) * q) * (1 + 0.012 * pd.unit(pd.band(rng.normal(0, 1, len(t)), 2, 14)))
    phase = np.cumsum(f * (1 + 0.45 * pd.unit(pd.band(rng.normal(0, 1, len(t)), 8, 60)))) / SR      # it never slips twice the same
    jerk = np.exp(-((phase * 0.5) % 1.0) / 0.11) * (0.5 + 0.5 * pd.unit(pd.band(rng.normal(0, 1, len(t)), 5, 40)))
    voice = sum(g * pd.unit(pd.band(jerk - jerk.mean(), lo, hi, 3)) for lo, hi, g in ((160, 420, 1.0), (480, 900, 0.8), (1100, 1900, 0.4)))
    return k.level(door, -4) + k.level(voice, -9)


def scythe_warning(rng):
    length = 1.5
    q = np.linspace(0, 1, int(length * SR))
    s = 0.45 * soil(rng, length) + climbing_creak(rng, length, -9, 6) * (0.15 + 0.85 * q ** 1.3)
    s += k.level(exactly(leather(rng, length, -9, 3), length), -13) * q
    return s


def scythe_out(rng):
    s = np.zeros(int(2.2 * SR))
    pd.add(s, k.level(pd.tear(rng, 0.75, 420, 380, 3000), -6), 0.0, False)
    pd.add(s, k.level(stone(rng, -5), -4), 0.0, False)
    pd.add(s, k.level(bone(rng, -4), -7), 0.02, False)
    pd.add(s, k.level(pd.close(rng, 130, 60, 0.10, 1.0), -6), 0.0, False)
    pd.add(s, k.level(k.fade(climbing_creak(rng, 1.3, 2, -6), 0.05, 0.6), -10), 0.30, False)   # it unfolds
    for at in (0.5, 0.82, 1.2):                                          # joints that lock
        pd.add(s, k.level(bone(rng, rng.uniform(-7, -3)), -9), at, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "whoosh_weapon_spin_*"), -7), -10), 1.0, False)
    pd.add(s, k.level(wet(rng, 1.2, 10, -8, -2), -13), 0.2, False)
    return s


def scythe_wind_up(rng):
    """0.7 s drawing back, 0.5 s of nothing but a tremble."""
    s = np.zeros(int(1.2 * SR))
    q = np.linspace(0, 1, int(0.7 * SR))
    pull = climbing_creak(rng, 0.7, -3, 11, 2600) * (0.25 + 0.75 * q)
    pull += k.level(exactly(leather(rng, 0.7, 0, 10), 0.7), -10) * q
    pd.add(s, k.fade(pull, 0.01, 0.045), 0.0, False)
    pd.add(s, k.level(bone(rng, 2)[: int(0.06 * SR)], -9), 0.67, False)  # it locks
    pd.add(s, k.fade(k.level(pd.creak(rng, 0.42, (24, 40), pd.sinew(rng, 1.2)), -27), 0.06, 0.05), 0.76, False)
    return s


def scythe_strike(rng):
    """The blow lands 0.2 s after the start: air, then what it cuts through."""
    s = np.zeros(int(1.3 * SR))
    n = int(0.46 * SR)
    t = np.arange(n) / SR
    middle = 0.2
    f = 260 + 900 * np.exp(-((t - middle) / 0.085) ** 2)
    air = np.zeros(n)
    noise = rng.normal(0, 1, n)
    for step in range(6):                                                # a band of noise that rushes past
        weight = np.exp(-((np.log2(f) - (8 + 0.5 * step)) / 0.42) ** 2)
        air += weight * pd.unit(pd.band(noise, 2 ** (7.75 + 0.5 * step), 2 ** (8.25 + 0.5 * step), 3))
    pd.add(s, k.level(k.fade(air * np.exp(-((t - middle) / 0.11) ** 2), 0.004, 0.05), -3), 0.0, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "whoosh_weapon_spin_*"), -2), -6), 0.0, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "whoosh_weapon_knife_swing_0[123]"), -8), -5), 0.10, False)
    pd.add(s, k.level(pd.close(rng, 110, 55, 0.09, 1.0), -7), 0.2, False)
    pd.add(s, k.level(bone(rng, -4), -9), 0.22, False)
    pd.add(s, k.level(wet(rng, 0.6, 5, -7, -1, 1.5), -12), 0.24, False)
    pd.add(s, k.level(k.fade(leather(rng, 0.7, 0, -8), 0.1, 0.5), -14), 0.42, False)
    return s


def scythe_hurt(rng):
    s = np.zeros(int(0.8 * SR))
    pd.add(s, k.level(k.pick(rng, "bullet_impact_body_flesh_*"), -4), 0.0, False)
    pd.add(s, k.level(bone(rng, -5), -5), 0.0, False)
    pd.add(s, k.level(k.fade(climbing_creak(rng, 0.45, 8, 2, 2600), 0.02, 0.15), -3), 0.04, False)       # it winces
    pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_mud_*"), -5), -10), 0.03, False)
    return s


def scythe_death(rng):
    s = np.zeros(int(3.2 * SR))
    pd.add(s, k.level(bone(rng, -6), -3), 0.0, False)
    pd.add(s, k.level(pd.tear(rng, 0.7, 420, 350, 2800), -7), 0.0, False)
    fall = climbing_creak(rng, 1.9, 5, -13, 2400) * np.linspace(1, 0.5, int(1.9 * SR))
    pd.add(s, k.level(k.fade(fall, 0.02, 0.3), -6), 0.1, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "whoosh_weapon_spin_*"), -9), -12), 1.2, False)
    pd.add(s, k.level(pd.close(rng, 100, 45, 0.16, 1.0), -4), 1.75, False)                               # it hits the ground
    pd.add(s, k.level(wet(rng, 0.9, 9, -11, -4, 1.6), -7), 1.76, False)
    pd.add(s, k.level(bone(rng, -8), -8), 1.78, False)
    return k.room(rng, s, 1.0, 0.25, 70, 2200, 0.14)


# ---- Quill: dry, rattling, hissing ----------------------------------------------------------------------------------------
def rattle(rng, length, rates, loud, semitones=0.0):
    """Hollow bristles that strike each other, like the tail of a snake: dry wood, never twice the same."""
    s = np.zeros(int(length * SR))
    at = 0.0
    beads = [k.pick(rng, "bullet_impact_wood_light_*") for _ in range(5)]
    while at < length - 0.02:
        q = at / length
        gain = np.interp(q, np.linspace(0, 1, len(loud)), loud) * rng.uniform(0.45, 1.0)
        bead = k.pitched(beads[rng.integers(len(beads))][: int(0.05 * SR)], rng.uniform(2, 9) + semitones)
        bead = bead + 0.25 * pd.modes(rng.uniform(0.82, 1.2, 3) * np.array((780, 1290, 2180)) * 2 ** (semitones / 12), (0.007, 0.006, 0.004), (1, 0.8, 0.5), rng, len(bead) / SR + 0.0001)[: len(bead)]
        pd.add(s, gain * k.fade(bead / (np.abs(bead).max() + 1e-9), 0.0004, 0.012), at, False)
        at += rng.uniform(0.75, 1.25) / np.interp(q, np.linspace(0, 1, len(rates)), rates)
    return s


def hiss(rng, length, semitones):
    x = k.pitched(k.raw(str(rng.choice(["snake_hiss_03", "snake_hiss_04"]))), semitones)
    return k.seconds(x, length, rng)


def quill_warning(rng):
    length = 1.5
    q = np.linspace(0, 1, int(length * SR))
    s = 0.22 * soil(rng, length)
    shake = 0.35 + 0.65 * np.clip(np.sin(pd.TAU * np.cumsum(3.2 + 3.0 * q) / SR), 0, 1)                 # it shakes in fits
    s += k.level(rattle(rng, length, (34, 48, 66), (0.25, 0.6, 1.0)) * shake, -4)
    s += k.level(rattle(rng, length, (20, 26, 38), (0.2, 0.6, 1.0), -9) * shake, -7)
    s += k.level(pd.band(hiss(rng, length, -4), 2200, 11000, 2) * q ** 1.2, -9)
    return s


def quill_out(rng):
    s = np.zeros(int(1.9 * SR))
    pd.add(s, k.level(stone(rng, -2), -4), 0.0, False)
    pd.add(s, k.level(pd.close(rng, 150, 75, 0.08, 1.0), -6), 0.0, False)
    pd.add(s, k.level(pd.tear(rng, 0.4, 600, 700, 4200), -9), 0.0, False)
    pd.add(s, k.level(rattle(rng, 1.4, (110, 70, 38, 20), (0.7, 1.0, 0.6, 0.1)), -5), 0.06, False)       # the bristles open
    pd.add(s, k.level(k.fade(hiss(rng, 1.2, -4), 0.05, 0.6), -12), 0.15, False)
    pd.add(s, k.level(wet(rng, 0.7, 6, -4, 3), -13), 0.1, False)
    return s


def quill_wind_up(rng):
    """It rattles faster and faster and is suddenly still, 0.13 s before the throw."""
    s = np.zeros(int(1.2 * SR))
    pd.add(s, k.fade(k.level(rattle(rng, 1.05, (30, 60, 115), (0.2, 0.55, 1.0)), -4), 0.004, 0.012), 0.0, False)
    pd.add(s, k.fade(k.level(rattle(rng, 1.05, (20, 40, 70), (0.2, 0.55, 1.0), -9), -9), 0.004, 0.012), 0.0, False)
    pull = np.concatenate([k.pick(rng, "bow_crossbow_arrow_draw_stretch1_*") for _ in range(3)])
    pull = exactly(k.glide(k.stretched(pull, 1.3, 0.06, rng), -4, 5), 1.05) * np.linspace(0.2, 1, int(1.05 * SR))
    pd.add(s, k.fade(k.level(pull, -7), 0.01, 0.012), 0.0, False)
    pd.add(s, k.fade(k.level(hiss(rng, 1.05, -3) * np.linspace(0, 1, int(1.05 * SR)) ** 2, -12), 0.004, 0.012), 0.0, False)
    return s


def quill_strike(rng):
    """A volley: the strings of a dozen bows and what whistles away."""
    s = np.zeros(int(1.2 * SR))
    for n, at in enumerate(np.sort(rng.uniform(0, 0.13, 9)) * np.r_[0, np.ones(8)]):
        pd.add(s, k.level(k.pitched(k.pick(rng, "bow_crossbow_arrow_shoot_type[123]_*"), rng.uniform(-5, 3)), -4 - 0.5 * n), at, False)
        m = int(rng.uniform(0.16, 0.4) * SR)
        t = np.arange(m) / m
        f = rng.uniform(1500, 3400) * 2 ** (-0.7 * t)
        whistle = np.sin(pd.TAU * np.cumsum(f) / SR) * 0.35 + pd.noise(rng, m, 1200, 5200)
        pd.add(s, k.level(whistle * np.exp(-3.2 * t) * (1 - np.exp(-t * 40)), -14), at + 0.015, False)
    pd.add(s, k.level(pd.thump(rng, 170, 85, 0.06, 1.0, 0.8), -6), 0.0, False)
    pd.add(s, k.level(pd.close(rng, 170, 85, 0.06, 1.0), -7), 0.0, False)
    pd.add(s, k.level(rattle(rng, 0.8, (60, 30, 14), (0.8, 0.4, 0.1)), -13), 0.12, False)
    return s


def quill_hurt(rng):
    s = np.zeros(int(0.7 * SR))
    pd.add(s, k.level(bone(rng, 1), -4), 0.0, False)
    pd.add(s, k.level(k.pick(rng, "bullet_impact_wood_heavy_*"), -6), 0.0, False)
    pd.add(s, k.level(rattle(rng, 0.62, (95, 60, 26), (1.0, 0.8, 0.2), 3), -2), 0.02, False)
    return pd.band(s, 500, 13000, 2)


def quill_death(rng):
    s = np.zeros(int(2.7 * SR))
    pd.add(s, k.level(bone(rng, -2), -3), 0.0, False)
    pd.add(s, k.level(k.fade(hiss(rng, 1.6, -9), 0.02, 0.8), -8), 0.05, False)
    pd.add(s, k.level(rattle(rng, 2.2, (120, 90, 40, 14, 6), (1.0, 0.8, 0.6, 0.35, 0.1), -3), -5), 0.02, False)
    for at in 0.25 + 1.6 * rng.beta(1.4, 2.0, 12):                       # needles fall on the paving
        pd.add(s, k.level(bone(rng, rng.uniform(3, 9))[: int(0.09 * SR)], rng.uniform(-18, -9)), at, False)
    pd.add(s, k.level(pd.close(rng, 120, 60, 0.10, 1.0), -8), 1.3, False)
    pd.add(s, k.level(wet(rng, 0.8, 6, -8, -1, 1.5), -12), 1.3, False)
    return s


# ---- cords ----------------------------------------------------------------------------------------------------------------
def cord(rng):
    """A rope of flesh that tightens at every beat of the nest: seven pulls in twenty seconds, little else."""
    beats, period = 7, 1 / pd.NEST_RATE
    s = np.zeros(int(round(beats * period * SR)))
    for b in range(beats):
        at = b * period
        k.ring_lay(s, k.fade(leather(rng, 0.62, -12, -5), 0.25, 0.16), at - 0.10, -13 + rng.uniform(-1, 1))
        k.ring_lay(s, pd.close(rng, 82, 48, 0.12, 1.0), at + 0.13 * period, -9)
        k.ring_lay(s, k.fade(sucking(rng, 0.75, -9, -14), 0.05, 0.4), at + 0.13 * period + 0.10, -17 + rng.uniform(-2, 1))
        for _ in range(3):
            pd.add(s, k.level(pd.blup(rng, rng.uniform(130, 330), 1.0), rng.uniform(-32, -24)), at + period * rng.uniform(0.35, 0.9))
    return s


def cord_snap(rng):
    s = np.zeros(int(3.4 * SR))
    pd.add(s, k.level(k.pitched(k.pick(rng, "bow_crossbow_arrow_shoot_type[12]_*"), -9), -3), 0.0, False)
    pd.add(s, k.level(k.pick(rng, "bullet_impact_body_flesh_*"), -3), 0.0, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_mud_*"), -4), -5), 0.012, False)
    pd.add(s, k.level(pd.close(rng, 150, 55, 0.13, 1.0), -4), 0.0, False)
    pd.add(s, k.level(pd.tear(rng, 0.45, 560, 420, 3600), -7), 0.01, False)
    n = int(0.55 * SR)                                                  # the end whips away towards the nest
    t = np.arange(n) / SR
    pd.add(s, k.level(pd.noise(rng, n, 380, 1700) * np.exp(-((t - 0.2) / 0.09) ** 2) * np.sin(pd.TAU * 9 * t) ** 2, -10), 0.12, False)
    pd.add(s, k.level(wet(rng, 1.1, 14, -9, -1, 1.5), -8), 0.25, False)
    pd.spray(rng, s, 0.05, 1.1, 22, 0.10)
    pd.add(s, k.level(pd.groan(rng, 2.1, 118, 52, 1.0), -8), 0.95, False)     # the nest feels it
    return k.room(rng, s, 1.4, 0.35, 70, 2400, 0.18)


# ---- hits on a nest ---------------------------------------------------------------------------------------------------------
def nest_shielded(rng):
    """That did little: a thud under a thick wet skin, and a pull that runs away along the cords."""
    length = 0.62
    s = np.zeros(int(length * SR))
    pd.add(s, k.level(pd.band(k.pitched(k.pick(rng, "bullet_impact_mud_*"), -9), 70, 700, 2), -3), 0.0, False)
    pd.add(s, k.level(pd.band(k.pitched(k.pick(rng, "bullet_impact_body_thump_*"), -5), 70, 800, 2), -3), 0.0, False)
    pd.add(s, k.level(pd.close(rng, 135, 75, 0.07, 1.0), -4), 0.0, False)
    n = int(0.48 * SR)
    q = np.arange(n) / n
    pull = exactly(k.glide(leather(rng, 0.8, -12, -6), 3, -5), 0.48)
    near, far = pd.band(pull, 250, 2200, 2), pd.band(pull, 200, 650, 2)      # it runs away: darker and softer
    pd.add(s, k.level((near * (1 - q) + far * q) * np.sin(np.pi * q ** 0.55) ** 0.8 * (1 - 0.7 * q), -9), 0.09, False)
    pd.add(s, k.level(k.fade(sucking(rng, 0.40, -9, -14), 0.03, 0.2), -13), 0.06, False)
    return s


def nest_wound(rng):
    """That hurt: open flesh that tears, and a short groan."""
    s = np.zeros(int(1.25 * SR))
    pd.add(s, k.level(k.pick(rng, "bullet_impact_body_flesh_*"), -3), 0.0, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_mud_*"), 1), -4), 0.004, False)
    pd.add(s, k.level(pd.close(rng, 160, 70, 0.08, 1.0), -7), 0.0, False)
    pd.add(s, k.level(pd.tear(rng, 0.38, 700, 480, 4600), -4), 0.015, False)
    pd.spray(rng, s, 0.04, 0.6, 14, 0.09)
    pd.add(s, k.level(wet(rng, 0.6, 9, -5, 1, 1.5), -9), 0.15, False)
    pd.add(s, k.level(k.fade(pd.groan(rng, 0.85, 172, 96, 1.0), 0.04, 0.35), -7), 0.22, False)
    return s


def clench(rng, length, down, f0, f1):
    """The whole nest cramps: flesh pulled tight at one blow, then a breath that does not get through."""
    s = np.zeros(int(length * SR))
    pd.add(s, k.level(pd.close(rng, 92 * 2 ** (down / 12), 40 * 2 ** (down / 12), 0.30, 1.0), -1), 0.0, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_mud_*"), -14 + down), -6), 0.0, False)
    pd.add(s, k.level(k.fade(leather(rng, 0.55, -19 + down, -13 + down), 0.01, 0.25), -10), 0.02, False)      # it tightens
    pd.add(s, k.level(k.fade(sucking(rng, 0.5, -16 + down, -22 + down), 0.01, 0.25), -11), 0.05, False)
    start = 0.42
    n = int((length - start) * SR)
    q = np.arange(n) / n
    roots = k.raw("S_GH_RootBreath_Loop")
    at = int(rng.integers(0, max(1, len(roots) - 2 * n)))
    air = exactly(k.pitched(roots[at: at + 2 * n], -6 + down), length - start)
    voice = exactly(pd.groan(rng, length - start, f0, f1, 1.0), length - start)
    # The throat closes again and again, and later it stays closed.
    choke = np.clip(0.5 + 0.9 * np.sin(2 * np.pi * np.cumsum(np.interp(q, (0, 1), (7.5, 4.0))) / SR + rng.uniform(0, 6)), 0.08, 1.0)
    shape = np.sin(np.pi * q ** 0.55) ** 1.1
    pd.add(s, k.level(air * choke * shape, -15), start, False)
    pd.add(s, k.level(voice * (0.35 + 0.65 * choke) * shape, -3), start, False)
    pd.add(s, k.level(pd.gurgle(rng, n, 120 * 2 ** (down / 12), 620, 8) * choke * shape, -15), start, False)
    # Most of it lies below the tusk's warning, the lowest of the four; the rest is for small speakers.
    return k.level(pd.band(s, 26, 105 * 2 ** (down / 12), 2), 0) + k.level(pd.band(s, 105, 1800, 1), -5)


def nest_clench(rng):
    return clench(rng, 1.75, 0, 66, 44)


def nest_clench_deep(rng):
    return clench(rng, 2.45, -5, 48, 31)


# ---- ruins ----------------------------------------------------------------------------------------------------------------
def gravel(rng, semitones):
    return k.pitched(k.pick(rng, str(rng.choice(["footstep_gravel_slide_*", "footstep_concrete_slide_*", "foley_object_push_pull_move_*"]))), semitones)


def ruin_gnaw(rng):
    """Slime works in the joints: grinding in pushes, mortar that trickles, now and then a stone that gives."""
    length = 24
    n = length * SR
    s = np.zeros(n)
    push = np.clip(0.4 + 0.75 * pd.unit(pd.band(rng.normal(0, 1, n), 0.06, 0.4)), 0.08, 1.1)
    for at in rng.uniform(0, length, 95):
        g = 20 * np.log10(push[int(at * SR) % n])
        k.ring_lay(s, k.fade(gravel(rng, rng.uniform(-12, -5)), 0.05, 0.12), at, -9 + g + rng.uniform(-6, 0))
    for at in rng.uniform(0, length, 60):
        k.ring_lay(s, k.fade(wet(rng, 0.5, 3, -11, -4), 0.02, 0.1), at, -14 + 20 * np.log10(push[int(at * SR) % n]) + rng.uniform(-5, 2))
    for at in rng.uniform(0, length, 13):
        k.ring_lay(s, stone(rng, rng.uniform(-9, -2)), at, rng.uniform(-14, -7))
    for at in rng.uniform(0, length, 9):
        k.ring_lay(s, k.fade(leather(rng, rng.uniform(0.6, 1.3), -11, -5), 0.15, 0.2), at, -14)
    for at in rng.uniform(0, length, 5):
        k.ring_lay(s, k.fade(k.pitched(k.pick(rng, "door_old_wooden_squeak_*"), -10), 0.03, 0.1), at, -17)
    return s


def ruin_wrapped(rng):
    s = np.zeros(int(3.2 * SR))
    q = np.linspace(0, 1, int(2.2 * SR))
    pd.add(s, k.level(leather(rng, 2.2, -12, -1) * np.sin(np.pi * q ** 1.3) ** 0.8, -4), 0.0, False)
    pd.add(s, k.level(pd.creak(rng, 2.0, (10, 46), pd.sinew(rng, 0.8)), -7), 0.1, False)
    pd.add(s, k.level(sucking(rng, 1.5, -10, -3), -8), 0.5, False)
    for at in (2.05, 2.2):                                               # it closes
        pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_mud_*"), -8), -5), at, False)
        pd.add(s, k.level(pd.close(rng, 100, 50, 0.12, 1.0), -6), at, False)
    for at in rng.uniform(0.6, 2.8, 9):
        pd.add(s, k.level(stone(rng, rng.uniform(-6, 1)), rng.uniform(-22, -13)), at, False)
    return k.fade(s, 0.03, 0.5)


def ruin_strains(rng):
    """Four seconds of a wall that gives, then the crack at 4.0 s; the collapse sounds take over there."""
    end = 4.0
    s = np.zeros(int(4.5 * SR))
    q = np.linspace(0, 1, int(end * SR))
    beam = k.glide(k.seconds(k.raw(str(rng.choice(["metal_low_creaking_ship_structure_01", "metal_low_creaking_ship_structure_03", "metal_low_creaking_ship_structure_10"]))), 4.6, rng), -5, 2)
    pd.add(s, k.level(pd.band(exactly(beam, end), 90, 3000, 2) * (0.25 + 0.75 * q ** 1.2), -8), 0.0, False)
    timber = k.glide(k.seconds(k.pick(rng, "door_creak_long_0[23]"), 5.0, rng), -14, -5)
    pd.add(s, k.level(pd.band(exactly(timber, end), 90, 1500, 2) * q ** 1.1, -8), 0.0, False)
    pd.add(s, k.level(exactly(leather(rng, end, -12, -2), end) * q ** 1.5, -10), 0.0, False)
    at, gap = 0.45, 0.62
    while at < end - 0.12:                                               # stones crack, sooner and sooner
        x = at / end
        pd.add(s, k.level(stone(rng, rng.uniform(-10, -3)), -15 + 9 * x), at, False)
        if rng.random() < 0.6:
            pd.add(s, k.level(gravel(rng, rng.uniform(-8, -2)), -19 + 9 * x), at + 0.04, False)
        at += gap
        gap *= 0.84
        gap = max(gap, 0.09)
    pd.add(s, k.level(pd.noise(rng, int(end * SR), 34, 120) * q ** 2, -9), 0.0, False)
    for x, db in ((stone(rng, -9), 1.5), (stone(rng, -5), 0), (k.pitched(k.pick(rng, "bullet_impact_wood_heavy_*"), -8), 0), (pd.close(rng, 130, 48, 0.14, 1.0), 0), (bone(rng, -12), -1)):
        pd.add(s, k.level(x[: int(0.5 * SR)], db), end, False)
    return s


# ---- vehicles -------------------------------------------------------------------------------------------------------------
def engine(length, start, end, name="S_Engine_GasHeavy_1"):
    x = k.raw(name)
    middle = x[len(x) // 5: -len(x) // 8]
    x = np.tile(middle, int(np.ceil(2.5 * length * SR / len(middle))))
    return pd.band(exactly(k.glide(x, start, end), length), 45, 2600, 2)


def steel(rng, semitones):
    return k.pitched(k.pick(rng, str(rng.choice(["metal_low_creak_squeak_*", "metal_scrape_deep_grind_squeak_0[24567]", "metal_tin_impacts_wobble_bend_*"]))), semitones)


def vehicle_caught(rng):
    s = np.zeros(int(1.8 * SR))
    for at, db in ((0.0, -3), (0.19, -6), (0.46, -8)):
        pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_mud_*"), -6), db), at, False)
        pd.add(s, k.level(k.pick(rng, "bullet_impact_body_flesh_*"), db - 3), at, False)
        pd.add(s, k.level(k.pitched(k.pick(rng, "metal_drum_impact_thud_*"), -1), db - 5), at + 0.004, False)
    pd.add(s, k.level(pd.close(rng, 120, 55, 0.12, 1.0), -5), 0.0, False)
    pd.add(s, k.level(sucking(rng, 1.1, -5, -11), -6), 0.3, False)
    pd.add(s, k.level(k.fade(leather(rng, 1.0, -8, -3), 0.05, 0.3), -9), 0.5, False)
    return s


def vehicle_climb(rng):
    """Slime that crawls over armour; under it the plates begin to give."""
    length = 20
    s = np.zeros(length * SR)
    for at in np.arange(0, length, 0.24) + rng.uniform(-0.1, 0.1, int(np.ceil(length / 0.24))):
        k.ring_lay(s, k.fade(sucking(rng, rng.uniform(0.35, 0.8), rng.uniform(-9, -4), rng.uniform(-9, -2)), 0.06, 0.12), at, rng.uniform(-21, -10))
    for at in rng.uniform(0, length, 34):
        k.ring_lay(s, k.pitched(k.pick(rng, "bullet_impact_mud_*"), rng.uniform(-9, -3)), at, rng.uniform(-19, -10))
    for at in (np.arange(8) + rng.uniform(0.1, 0.8, 8)) * length / 8:
        x = steel(rng, rng.uniform(-8, -3))
        k.ring_lay(s, k.fade(pd.band(x, 90, 5000, 2), 0.02, 0.1), at, rng.uniform(-11, -6))
    for at in rng.uniform(0, length, 16):                                # rivets
        k.ring_lay(s, pd.modes((690, 1340, 2210, 3170), (0.05, 0.035, 0.02, 0.012), (1, 0.8, 0.5, 0.3), rng, 0.3), at, rng.uniform(-24, -14))
    return s


def vehicle_groan(rng):
    """The warning the owner has to notice: a hull that bends and an engine that is held fast."""
    length = 3.4
    s = np.zeros(int(length * SR))
    q = np.linspace(0, 1, int(length * SR))
    pd.add(s, k.level(k.pitched(k.pick(rng, "metal_tin_impacts_deep_*"), -6), -5), 0.0, False)
    pd.add(s, k.level(pd.close(rng, 130, 60, 0.10, 1.0), -6), 0.0, False)
    hull = k.glide(k.seconds(k.raw(str(rng.choice(["metal_low_creaking_ship_structure_01", "metal_low_creaking_ship_structure_03", "metal_low_creaking_ship_structure_10"]))), 4.0, rng), 5, -4)
    pd.add(s, k.level(pd.band(exactly(hull, length), 130, 4000, 2) * np.sin(np.pi * q ** 0.7) ** 0.7, -3), 0.0, False)
    for at, n in ((0.12, 4), (0.95, 5), (1.9, 6)):
        pd.add(s, k.level(k.pitched(k.raw("metal_scrape_deep_grind_squeak_0%d" % n), rng.uniform(-6, -2)), -6), at + rng.uniform(0, 0.15), False)
    labour = engine(length, 2, -6) * np.interp(q, (0, 0.12, 0.3, 0.45, 0.6, 0.8, 1), (0.2, 1, 0.55, 1, 0.5, 0.8, 0))
    pd.add(s, k.level(labour, -8), 0.0, False)
    for at in (0.7, 1.42, 2.3):                                          # rivets fly
        pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_metal_heavy_*"), -3)[: int(0.35 * SR)], -9), at + rng.uniform(-0.1, 0.1), False)
    pd.add(s, k.level(sucking(rng, 2.6, -9, -4), -12), 0.5, False)
    return k.fade(s, 0.002, 0.5)


def vehicle_taken(rng):
    """Five seconds: the engine drowns, the hull is pressed, the last air, and at 4.6 s the gulp."""
    s = np.zeros(int(5.2 * SR))
    q = np.linspace(0, 1, len(exactly(np.zeros(1), 2.3)))
    choke = engine(2.3, 0, -17) * np.interp(q, (0, 0.3, 0.36, 0.5, 0.56, 0.74, 0.8, 1), (1, 1, 0.25, 0.9, 0.2, 0.7, 0.1, 0))
    pd.add(s, k.level(choke, -6), 0.0, False)
    for at, db in ((0.0, -4), (0.8, -5), (1.7, -4), (2.7, -7), (3.5, -9)):
        pd.add(s, k.level(k.pitched(k.pick(rng, "metal_tin_impacts_wobble_bend_*"), rng.uniform(-10, -6)), db), at, False)
        pd.add(s, k.level(k.pitched(k.pick(rng, "metal_drum_impact_thud_*"), rng.uniform(-6, -2)), db), at, False)
        pd.add(s, k.level(steel(rng, rng.uniform(-9, -5)), db - 3), at + 0.12, False)
    pd.add(s, k.level(sucking(rng, 4.2, -5, -14), -6), 0.2, False)
    for _ in range(26):                                                  # the last air comes up
        at = rng.uniform(1.4, 4.4)
        pd.add(s, k.level(pd.blup(rng, rng.uniform(70, 260), 1.0), rng.uniform(-18, -9)), at, False)
    s *= np.interp(np.arange(len(s)) / SR, (0, 3.9, 4.4, 4.55, 5.2), (1, 1, 0.25, 0.1, 0.1))
    n = int(0.5 * SR)                                                    # the throat closes
    t = np.arange(n) / n
    f = 210 * 2 ** (-1.4 * t)
    gulp = np.sin(pd.TAU * np.cumsum(f) / SR) * np.sin(np.pi * t ** 0.5) ** 1.5 + 0.5 * pd.gurgle(rng, n, 160, 900, 20) * np.exp(-5 * t)
    pd.add(s, k.level(gulp, -2), 4.55, False)
    pd.add(s, k.level(pd.close(rng, 120, 40, 0.14, 1.0), -3), 4.6, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "bullet_impact_mud_*"), -9), -6), 4.6, False)
    return k.room(rng, s, 1.0, 0.25, 60, 1500, 0.10)


def vehicle_freed(rng):
    s = np.zeros(int(1.6 * SR))
    pd.add(s, k.level(pd.tear(rng, 0.7, 460, 380, 3200), -4), 0.0, False)
    pd.add(s, k.level(sucking(rng, 0.55, -8, 5), -4), 0.0, False)
    for at, db in ((0.42, -4), (0.62, -8), (0.9, -11)):
        pd.add(s, k.level(k.pick(rng, "bullet_impact_mud_*"), db), at, False)
    pd.add(s, k.level(k.pitched(k.pick(rng, "metal_tin_impacts_soft_*"), 2), -9), 0.44, False)
    return s


# ---- the cover ------------------------------------------------------------------------------------------------------------
def breath(rng):
    """Forty seconds, five breaths of different length and long stillness between them."""
    length = 40
    s = np.zeros(length * SR)
    roots = k.raw("S_GH_RootBreath_Loop")
    for at, long_ in ((1.0, 3.4), (9.2, 2.9), (16.0, 4.1), (26.5, 3.0), (33.4, 3.7)):
        m = len(exactly(np.zeros(1), long_))
        q = np.arange(m) / m
        start = int(rng.integers(0, len(roots) - 2 * m)) if len(roots) > 2 * m else 0
        air = exactly(k.pitched(roots[start: start + 2 * m], -7), long_)
        into = 0.55 * pd.gurgle(rng, m, 260, 1150, 9) * np.sin(np.pi * np.clip(q / 0.42, 0, 1)) ** 1.6
        out = pd.gurgle(rng, m, 130, 640, 7) * np.sin(np.pi * np.clip((q - 0.46) / 0.54, 0, 1) ** 0.6) ** 1.6
        k.ring_lay(s, into + out, at, -8)
        k.ring_lay(s, air * np.sin(np.pi * q) ** 1.5, at, -13)
        k.ring_lay(s, k.fade(leather(rng, 0.40 * long_, -15, -9), 0.3, 0.3), at + 0.02 * long_, -18)      # skin that stretches
        for _ in range(4):
            pd.add(s, k.level(pd.blup(rng, rng.uniform(80, 260), 1.0), rng.uniform(-27, -19)), at + long_ * rng.uniform(0.5, 1.2))
    return s


def call(rng, length, names, semitones, bend, f0, dark):
    """Something calls a street away: a voice bent far down over air pressed out of a hollow body."""
    s = np.zeros(int((length + 1.6) * SR))
    n = int(length * SR)
    q = np.arange(n) / n
    hull = np.sin(np.pi * q ** 0.75) ** 1.3
    voice = k.pitched(k.pick(rng, names), semitones)
    voice = k.glide(k.stretched(voice, max(1.0, 1.5 * n / len(voice)), 0.16, rng), 0, bend)
    pd.add(s, k.level(exactly(voice, length) * hull, -5), 0.0, False)
    curve = 2 ** ((2.5 * np.sin(np.pi * q ** 0.6) + bend * q ** 1.6) / 12)
    phase = np.cumsum(f0 * curve * (1 + 0.012 * pd.unit(pd.band(rng.normal(0, 1, n), 1, 6)))) / SR
    pulse = np.exp(-(phase % 1.0) / 0.2) + 0.03 * rng.normal(0, 1, n)
    throat = sum(g * pd.unit(pd.band(pulse - pulse.mean(), lo, hi, 3)) for lo, hi, g in ((70, 210, 1.0), (260, 470, 0.8), (560, 850, 0.4)))
    pd.add(s, k.level(throat * hull, -5), 0.0, False)
    pd.add(s, k.level(pd.gurgle(rng, n, 200, 1000, 8) * hull, -18), 0.0, False)
    s = k.room(rng, s, 2.8, 0.75, 70, dark, 0.85)
    return pd.band(k.fade(s, 0.15, 0.9), 45, dark, 2)


def call_small(rng):
    return call(rng, 1.7, "bird_black_swan_honk_call_*", -19, -4, 150, 2000)


def call_middle(rng):
    return call(rng, 2.8, "goat_call_*", -23, -6, 104, 1600)


def call_deep(rng):
    return call(rng, 4.2, "train_horn_*", -21, -8, 66, 1300)


# name: maker, loop, loudness of the loudest 0.4 s in LUFS, takes, how sharp the start has to be (ms, 0 = no matter), exact length
SOUNDS = {
    "Lancet_Warning": (lancet_warning, False, -15, 2, 0, 0.8), "Lancet_BreakOut": (lancet_out, False, -15, 3, 25, 0), "Lancet_Strike": (lancet_strike, False, -16, 3, 25, 0),
    "Tusk_Warning": (tusk_warning, False, -13, 2, 0, 2.5), "Tusk_BreakOut": (tusk_out, False, -11, 2, 25, 0), "Tusk_Strike": (tusk_strike, False, -11, 2, 25, 0),
    "Tusk_Hurt": (tusk_hurt, False, -18, 3, 25, 0), "Tusk_Death": (tusk_death, False, -15, 1, 25, 0),
    "Scythe_Warning": (scythe_warning, False, -14, 2, 0, 1.5), "Scythe_BreakOut": (scythe_out, False, -13, 2, 25, 0), "Scythe_WindUp": (scythe_wind_up, False, -14, 2, 0, 1.2),
    "Scythe_Strike": (scythe_strike, False, -13, 3, 0, 0), "Scythe_Hurt": (scythe_hurt, False, -18, 3, 25, 0), "Scythe_Death": (scythe_death, False, -14, 1, 25, 0),
    "Quill_Warning": (quill_warning, False, -14, 2, 0, 1.5), "Quill_BreakOut": (quill_out, False, -14, 2, 25, 0), "Quill_WindUp": (quill_wind_up, False, -14, 2, 0, 1.2),
    "Quill_Strike": (quill_strike, False, -13, 3, 25, 0), "Quill_Hurt": (quill_hurt, False, -18, 3, 25, 0), "Quill_Death": (quill_death, False, -15, 1, 25, 0),
    "Cord": (cord, True, -26, 1, 0, 20.0), "CordSnap": (cord_snap, False, -12, 1, 25, 0),
    "RuinGnaw": (ruin_gnaw, True, -21, 1, 0, 24.0), "RuinWrapped": (ruin_wrapped, False, -17, 2, 0, 0), "RuinStrains": (ruin_strains, False, -12, 3, 0, 4.5),
    "VehicleClimb": (vehicle_climb, True, -19, 1, 0, 20.0), "VehicleCaught": (vehicle_caught, False, -15, 2, 25, 0), "VehicleGroan": (vehicle_groan, False, -12, 2, 0, 0),
    "VehicleTaken": (vehicle_taken, False, -12, 2, 0, 0), "VehicleFreed": (vehicle_freed, False, -16, 2, 0, 0),
    "Breath": (breath, True, -25, 1, 0, 40.0), "Call_1": (call_small, False, -20, 1, 0, 0), "Call_2": (call_middle, False, -19, 1, 0, 0), "Call_3": (call_deep, False, -18, 1, 0, 0),
    "NestShielded": (nest_shielded, False, -18, 3, 25, 0), "NestWound": (nest_wound, False, -15, 3, 25, 0),
    # New ones go to the end: the random choices of the others hang on their place in this list.
    "NestClench": (nest_clench, False, -14, 2, 25, 0), "NestClenchDeep": (nest_clench_deep, False, -14, 2, 25, 0),
    "Tusk_WindUp": (tusk_lead, False, -20, 2, 0, 1.0),
}
CANDIDATES = 20


def volume(name):
    """Every wave is made at the loudness it has to have, so the set plays them all at 1."""
    return 1.0


PEAK = -1.5


# ---- judging --------------------------------------------------------------------------------------------------------------
def weighted(x):
    """What the ear makes of it: the K curve of ITU-R BS.1770."""
    from scipy import signal
    y = signal.lfilter([1.53512485958697, -2.69169618940638, 1.19839281085285], [1.0, -1.69065929318241, 0.73248077421585], x)
    return signal.lfilter([1.0, -2.0, 1.0], [1.0, -1.99004745483398, 0.99007225036621], y)


def loudest(x, window=0.4):
    """Loudest stretch in LUFS, the same way a loudness meter shows "momentary"."""
    y = np.pad(weighted(x), (0, int(window * SR))) ** 2
    c = np.concatenate([[0], np.cumsum(y)])
    m, hop = int(window * SR), int(0.02 * SR)
    at = np.arange(0, max(len(x) - m // 2, 1), hop)
    return float(-0.691 + 10 * np.log10((c[at + m] - c[at]).max() / m + 1e-12))


def small_speaker(x):
    return pd_bands.high_pass(x, SR, 180.0)


def attack_ms(x):
    """From a tenth to the largest level of the first 0.3 s, in 2 ms steps."""
    m = int(0.002 * SR)
    e = np.sqrt((x[: int(0.3 * SR) // m * m].reshape(-1, m) ** 2).mean(axis=1))
    top = int(np.argmax(e > 0.7 * e.max()))
    first = int(np.argmax(e > 0.1 * e.max()))
    return 2.0 * (top - first)


def clicks(x):
    """Largest jump between two samples against what is usual around it; a cut shows as a lonely jump."""
    d = np.abs(np.diff(x, 2, prepend=[x[0], x[0]]))
    m = 256
    d = d[: len(d) // m * m].reshape(-1, m)
    return float((d.max(axis=1) / (np.sqrt((d ** 2).mean(axis=1)) + 1e-4)).max())


def finish(x, loop, target, exact):
    x = pd.band(x - x.mean(), 28, 14000, 3)
    if exact:
        x = exactly(x, exact)
    if not loop:
        quiet = 0.003 if exact and exact < 1.6 else 0.12
        x = k.fade(x, 0.0008, quiet)
    limit = 10 ** (PEAK / 20)
    over = 1.0
    for _ in range(4):                                                   # louder, then a soft knee, until both fit
        x = x * 10 ** ((target - loudest(x)) / 20)
        over = max(over, np.abs(x).max() / limit)
        knee, a = 0.5 * limit, np.abs(x)
        x = np.where(a > knee, np.sign(x) * (knee + (limit - knee) * np.tanh((a - knee) / (limit - knee))), x)
    return x, 20 * np.log10(over)


def score(x, limited, sharp):
    """Lower is better: what a small speaker loses, a dull start, how much the limiter had to take."""
    lost = loudest(x) - loudest(small_speaker(x))
    blunt = max(attack_ms(x) - sharp, 0) / 10 + attack_ms(x) / 100 if sharp else 0
    return round(max(lost - 1.5, 0) + 0.2 * lost + blunt + 0.35 * max(limited - 6, 0) + 0.05 * limited, 2)


def main():
    import soundfile
    os.makedirs(OUT, exist_ok=True)
    path = OUT + "report.json"
    report = json.load(open(path)) if os.path.exists(path) else {}
    for index, (name, (maker, loop, target, takes, sharp, exact)) in enumerate(SOUNDS.items()):
        if len(sys.argv) > 1 and not any(name.startswith(a) for a in sys.argv[1:]):
            continue
        made = []
        for seed in range(1 if loop and len(sys.argv) < 2 else (3 if loop else CANDIDATES)):
            x, limited = finish(maker(np.random.default_rng(9000 + 100 * index + seed)), loop, target, exact)
            made.append((score(x, limited, sharp), seed, limited, x))
        made.sort(key=lambda c: c[0])
        for take, (points, seed, limited, x) in enumerate(made[:takes]):
            file = "S_PD_%s%s" % (name, "" if take == 0 else "_T%d" % (take + 1))
            soundfile.write(OUT + file + ".wav", x, SR, subtype="PCM_16")
            r = dict(seconds=round(len(x) / SR, 3), loudest=round(loudest(x), 1), small=round(loudest(small_speaker(x)), 1), peak=round(float(20 * np.log10(np.abs(x).max())), 1),
                     attack_ms=attack_ms(x), limited_db=round(limited, 1), click=round(clicks(x), 1), score=points, seed=seed, of=len(made), worst=made[-1][0])
            if loop:
                step = np.abs(np.diff(x))
                r["seam"] = round(abs(float(x[0] - x[-1])) / float(np.percentile(step, 99)), 2)
            else:
                r["ends"] = [round(abs(float(x[0])), 4), round(abs(float(x[-1])), 4)]
            report[file] = r
            print("%-26s %s" % (file, " ".join("%s=%s" % i for i in r.items())))
    json.dump(report, open(path, "w"), indent=1)


if __name__ == "__main__":
    main()
