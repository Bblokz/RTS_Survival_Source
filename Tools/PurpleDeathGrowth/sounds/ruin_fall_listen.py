"""Falling ruins as the game mixes them, calculated without a game: numbers, and one file to listen to.

    python ruin_fall_listen.py now|better          numbers of single falls, a house front of 8 walls, and 30 walls in 3 s
    python ruin_fall_listen.py now|better file     also writes Saved/Paris/death2/sound/falls/ruin_falls_<which>.mp3 and .txt

Copied from the game: times and limits of ruins-fall, the ear on the ground, Att_Collapse (full to 20 m, silent at 60 m), the compressor
of the effects mix and the limiter behind it. Left out: the shell's own explosion, direction, reverb.
"""
import os
import subprocess
import sys

import numpy as np
import soundfile
from scipy import signal

import pd_danger as d
import ruin_fall_levels as v

SR = v.SR
HOME = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/sound/falls/"
SMALL, MIDDLE, BIG = 0, 1, 2
PAN = 0.7071          # a sound straight ahead reaches each of the two speakers this much weaker
# set: layer -> (recordings, loudness factor, goes through the effects mix[, speed])
NOW = {"strain": (1.0, 1.0, 1.0), "steal": 0.0, "limits": {"crack": 4, "impact": 5, "trickle": 3}, "shares": {"fall": "crack"}, "trickle_after": 0.0, "sets": [
    {"crack": ("Sound_Stone", 1.27 * 0.75, False), "impact": (v.STONE, v.CUE * 0.75, False)},
    {"crack": (v.RUBBLE, v.CUE * 0.85, True), "impact": (v.MEDIUM, v.CUE * 0.85, True), "trickle": (v.TRICKLE, 0.85, False)},
    {"crack": (v.RUBBLE, v.CUE, True), "fall": (v.STONE, v.CUE, False), "impact": (v.LARGE, v.CUE, True), "trickle": (v.TRICKLE, 1.0, False)}]}
BETTER = {"strain": (0.2, 0.4, 1.0), "steal": 0.4, "limits": {"crack": 6, "impact": 5}, "shares": {"fall": "crack"}, "trickle_after": 0.0, "sets": [
    {"crack": ("Sound_Stone", 0.25, True), "fall": (v.STONE, 0.22, True, 0.85), "impact": (v.STONE, 0.45, True)},
    {"crack": (v.RUBBLE, 0.20, True), "fall": (v.STONE, 0.40, True, 0.8), "impact": (v.MEDIUM, 0.40, True)},
    {"crack": (v.RUBBLE, 0.30, True), "fall": (v.STONE, 0.65, True, 0.75), "impact": (v.LARGE, 0.75, True)}]}
HIT = {False: (1.4, 2.7, 2.9), True: (3.5, 3.0, 3.1)}      # measured: seconds until the wall hits; felled, eaten
STRAIN_BEFORE = 4.0


def distance_gain(metres):
    return float(np.clip(1 - (metres - 20) / 40, 0, 1))


def walls_to_plays(rng, plan, walls):
    """walls: (time, size, eaten, metres) -> what is started: (time, layer, sound, passes the effects mix, metres)."""
    plays = []
    for time, size, eaten, metres in walls:
        layers = plan["sets"][size]
        at = {"crack": time, "fall": time + (1.0 if eaten else 0.9), "impact": time + HIT[eaten][size]}
        at["trickle"] = at["impact"] + plan["trickle_after"]
        for layer, (pattern, volume, mixed, *slow) in layers.items():
            if layer == "crack" and eaten:
                continue
            x = v.heard(str(rng.choice(v.files(pattern)))) * volume * distance_gain(metres)
            speed = rng.uniform(0.92, 1.06) * (slow[0] if slow else 1.0)
            x = np.interp(np.arange(0, len(x) - 1, speed), np.arange(len(x)), x)
            if layer == "trickle":
                start = int(rng.uniform(0, 14) * SR)
                x = d.k.fade(x[start: start + 6 * SR], 0.0, 6.0)
            plays.append([at[layer], layer, x, mixed, metres])
        if eaten:
            plays.append([time - STRAIN_BEFORE, "strain", v.heard(v.files("S_PD_RuinStrains*")[0]) * plan["strain"][size], True, metres])
    return sorted(plays, key=lambda p: p[0])


def limit_voices(plan, plays):
    """The engine's rule: the farthest one stops, a new one that is the farthest itself does not start."""
    running, kept, cut, refused = {}, [], 0, 0
    for play in plays:
        group = plan["shares"].get(play[1], play[1])
        most = plan["limits"].get(group)
        active = [p for p in running.get(group, []) if p[0] + len(p[2]) / SR > play[0]]
        if most and len(active) >= most:
            victim = max(active, key=lambda p: (p[4], -p[0]))
            if victim[4] < play[4]:
                refused += 1
                running[group] = active
                continue
            keep = int((play[0] - victim[0]) * SR)
            tail = victim[2][keep: keep + int(plan["steal"] * SR) + 1]
            audible = d.loudest(victim[2][keep:]) > -30 if len(victim[2]) - keep > 2000 else False
            cut += audible
            victim[2] = np.concatenate([victim[2][:keep], tail * np.linspace(1, 0, len(tail))])
            active.remove(victim)
        running[group] = active + [play]
        kept.append(play)
    return kept, cut, refused


def follow(level_db, attack, release):
    """Envelope in steps of 1 ms."""
    out, now = np.empty(len(level_db)), -96.0
    a, r = np.exp(-1 / max(attack, 0.01)), np.exp(-1 / release)
    for n, target in enumerate(level_db):
        c = a if target > now else r
        now = target + c * (now - target)
        out[n] = now
    return out


def dynamics(x, threshold, ratio, knee, attack, release, before=0.0, after=0.0, peak=False):
    """Returns the sound and how much was taken away at most, in dB."""
    x = x * 10 ** (before / 20)
    m = SR // 1000
    blocks = np.pad(x, (0, -len(x) % m)).reshape(-1, m)
    level = np.abs(blocks).max(axis=1) if peak else np.sqrt((blocks ** 2).mean(axis=1))
    over = follow(20 * np.log10(level + 1e-5), attack, release) - threshold
    slope = 1 - 1 / ratio
    if knee:
        cut = np.where(over < -knee / 2, 0, np.where(over > knee / 2, over * slope, slope * (over + knee / 2) ** 2 / (2 * knee)))
    else:
        cut = np.maximum(over, 0) * slope
    gain = np.interp(np.arange(len(x)) / m, np.arange(len(cut)) + 0.5, -cut)
    return x * 10 ** ((gain + after) / 20), float(cut.max())


def mix(plays, lead=0.0):
    first = min(p[0] for p in plays) - lead
    length = int((max(p[0] + len(p[2]) / SR for p in plays) - first) * SR) + SR // 2
    buses = {True: np.zeros(length), False: np.zeros(length)}
    for time, _, x, mixed, _ in plays:
        at = int((time - first) * SR)
        buses[mixed][at: at + len(x)] += PAN * x
    effects, glued = dynamics(buses[True], -18, 3, 8, 6, 140, after=3)
    effects, limited = dynamics(effects, -1, 20, 0, 1, 120, before=2, peak=True)
    return effects + buses[False], glued, limited, first


def scenes(rng):
    front, t = [], 0.0
    for size in (BIG, BIG, BIG, MIDDLE, MIDDLE, MIDDLE, SMALL, SMALL):
        front.append((t, size, False, 15.0 + rng.uniform(0, 8)))
        t += rng.uniform(0.5, 1.5)
    heavy = [(rng.uniform(0, 3), int(rng.choice([BIG, MIDDLE, SMALL], p=[0.4, 0.4, 0.2])), False, rng.uniform(5, 45)) for _ in range(30)]
    return [("small, felled by a shell", [(0, SMALL, False, 15)]), ("medium, felled by a shell", [(0, MIDDLE, False, 15)]), ("large, felled by a shell", [(0, BIG, False, 15)]),
            ("large, eaten by the growth", [(0, BIG, True, 15)]), ("a whole house front, 8 walls", front), ("30 walls in 3 seconds", heavy),
            ("medium, eaten by the growth", [(0, MIDDLE, True, 15)]), ("small, eaten by the growth", [(0, SMALL, True, 15)])]


def silent_seconds(x, first, wall):
    """How long the last silence before the hit is: below -38 LUFS nothing is left of a fall in a battle."""
    _, size, eaten, _ = wall
    c = v.curve(x)[int(-first * 10): int((HIT[eaten][size] - first) * 10)]
    loud = np.nonzero(c > -38)[0]
    return (len(c) - 1 - loud[-1]) / 10 if len(loud) else len(c) / 10


def main():
    which = sys.argv[1]
    plan = NOW if which == "now" else BETTER
    parts, at = [], 0.0
    lines = ["Falling ruins, %s. Calculated from the recordings, the measured times and the mix of the game; not recorded in the game." % ("as they are now" if which == "now" else "PROPOSED values"),
             "Not in it: the shell's own explosion, the direction, the echo. All about 15 m from the ear; the 30 walls 5 to 45 m.", ""]
    for n, (name, walls) in enumerate(scenes(np.random.default_rng(12))):
        rows = []
        for seed in range(5):
            rng = np.random.default_rng(100 * n + seed)
            kept, cut, refused = limit_voices(plan, walls_to_plays(rng, plan, walls))
            x, glued, limited, first = mix(kept)
            hit = min(p[0] for p in kept if p[1] == "impact") - first
            x = x / PAN                   # both speakers together
            before = d.loudest(x[: int(hit * SR)]) if hit > 0.2 else -99
            gap = silent_seconds(x, first, walls[0]) if len(walls) == 1 else 0
            rows.append((d.loudest(x), before, d.loudest(x[int(hit * SR):]), gap, cut, refused, glued, limited, np.abs(x).max()))
            if seed == 0:
                sample = x
        r = np.median(np.array(rows), axis=0)
        print("%-30s loudest %5.1f | before hit %5.1f, from hit %5.1f, silent before the hit %3.1f s | cut off %3.0f, not started %3.0f | compressor %4.1f, limiter %4.1f dB, peak %.2f"
              % ((name,) + tuple(r)))
        lines.append("%d:%04.1f  %s" % (int(at // 60), at % 60, name))
        parts += [sample, np.zeros(SR)]
        at += len(sample) / SR + 1
    if sys.argv[2:] == ["file"]:
        whole = np.concatenate(parts)
        print("whole file: peak %.2f, %.0f s" % (np.abs(whole).max(), at))
        wave = HOME + "ruin_falls_%s.wav" % which
        soundfile.write(wave, np.clip(whole * 0.66, -1, 1), SR, subtype="PCM_16")
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wave, "-b:a", "192k", wave[:-3] + "mp3"], check=True)
        os.remove(wave)
        open(wave[:-3] + "txt", "w", encoding="utf8").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
