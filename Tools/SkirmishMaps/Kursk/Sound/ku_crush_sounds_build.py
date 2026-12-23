"""Crushable prop sounds, step 2: cut, layer, clean and level the raw takes into the 33 final waves (offline).

Usage: python ku_crush_sounds_build.py          (needs numpy + ffmpeg; deterministic; about 60 s)
Reads  Saved/SkirmishMaps/Kursk/agents/sound/raw/*.mp3 (ku_crush_sounds_generate.py)
Writes Saved/SkirmishMaps/Kursk/agents/sound/wav/S_KU_Crush_<Group>_<1..3>.wav (48 kHz, 16 bit, mono) and
       build_stats.json. Exit code 1 when a wave misses a check. Then: ku_crush_sounds_look.py wav, look at the pictures.

To change a sound, edit its row in RECIPES. A layer is (take, from_s, length_s, start_s, dB, pitch); every layer is levelled
to the same loudness (100 ms window) before its dB, as in the Berlin furniture recipes, whose helpers and meter are reused.
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ku_crush_sounds_look as look  # noqa: E402  (also puts the Berlin furn_audio.py on the path)

fa = look.fa
RATE = fa.RATE
RAW, WAV = look.ROOT + 'raw/', look.ROOT + 'wav/'
TARGET_LUFS = -16.0          # Berlin furniture wave level (loudest 400 ms), 0.3 dB under Cue_FarmCrush_Wood in game
LAYER_LUFS = -20.0
CEILING_DB = -1.0
# cue volumes as in ku_crush_sounds_import.py (here only for the in-game numbers)
CUE_VOLUME = dict(DryGrass=0.55, Wheat=0.55, Rock=0.75, FenceWood=0.75, Stump=0.75, ScrapMetal=0.75,
                  Stalks=0.36, Reeds=0.31, Twigs=0.45, Leaves=0.42, Tumbleweed=0.38)
PLANTS = ('Stalks', 'Reeds', 'Twigs', 'Leaves', 'Tumbleweed')     # small plant patches: extra checks, see patches_loudness
CLICK_DB = 14.0              # PLANTS: thin twigs are 1 ms clicks; per layer a peak may stand this far over its loudness, so that
                             # the final limiter does not have to pull the whole crunch down around each click
GAP_MAX_MS = 60              # check for PLANTS: longest near-silence between the first and the last sound
MODULATOR_MID = 0.94
# Wheat is quieter: a field replays its cue every 0.45 s, so three of these long rustles overlap. At 0.75 ten in a row
# read -14.9 LUFS, louder than any existing collapse cue; at 0.55 they read as the other groups do.
HUM_HZ = (200.0, 400.0)      # the generator leaves faint steady lines here in most takes; every take is notched
HUM_MAX_DB = 6.0             # check: line against its neighbours in the second half of the final wave

# group -> high-pass Hz, treble shelf dB above 7 kHz, max attack ms, (min, max) seconds
STYLE = {
    'DryGrass': (250.0, -4.0, 40, (0.35, 0.8)),
    'Wheat': (220.0, -5.0, 60, (1.2, 1.7)),
    'Rock': (85.0, 0.0, 15, (0.6, 1.2)),
    'FenceWood': (90.0, 0.0, 15, (0.6, 1.1)),
    'Stump': (75.0, 0.0, 25, (0.8, 1.3)),
    'ScrapMetal': (90.0, 0.0, 25, (0.8, 1.3)),
    'Stalks': (130.0, -4.0, 15, (0.7, 1.1)),
    'Reeds': (110.0, -6.0, 25, (1.2, 1.6)),
    'Twigs': (220.0, -4.0, 15, (0.35, 0.6)),
    'Leaves': (100.0, -10.0, 25, (0.45, 0.8)),
    'Tumbleweed': (600.0, 0.0, 25, (0.4, 0.8)),
}
# group -> three (seconds, layers)
RECIPES = {
    'DryGrass': [
        (0.60, [('DryGrass_05', 0.095, 0.55, 0.0, 0, 1.0), ('DryGrass_01', 0.055, 0.30, 0.0, -4, 0.7)]),
        (0.55, [('DryGrass_06', 0.045, 0.45, 0.0, 0, 0.9), ('DryGrass_02', 0.33, 0.35, 0.06, -5, 1.0)]),
        (0.65, [('DryGrass_02', 0.345, 0.45, 0.0, 0, 0.9), ('DryGrass_05', 0.13, 0.40, 0.0, -1, 0.7), ('DryGrass_04', 0.40, 0.35, 0.10, -5, 0.8)]),
    ],
    'Wheat': [
        (1.50, [('Wheat_06', 0.10, 1.40, 0.0, 0, 0.9), ('DryGrass_06', 0.045, 0.40, 0.0, -2, 0.8), ('Wheat_05', 0.30, 1.10, 0.15, -4, 0.85)]),
        (1.45, [('Wheat_07', 0.13, 1.40, 0.0, 0, 0.95), ('DryGrass_05', 0.095, 0.50, 0.0, -2, 0.75), ('Wheat_04', 0.20, 0.95, 0.05, -5, 0.85)]),
        (1.40, [('Wheat_02', 0.28, 1.20, 0.0, 0, 0.9), ('DryGrass_01', 0.055, 0.25, 0.0, -2, 0.75), ('Wheat_03', 0.30, 0.85, 0.10, -3, 0.8)]),
    ],
    'Rock': [
        (0.90, [('Rock_07', 0.0, 0.90, 0.0, 0, 0.95), ('Rock_03', 0.05, 0.60, 0.12, -9, 1.0)]),
        (0.95, [('Rock_05', 0.405, 0.30, 0.0, -1, 0.9), ('Rock_08', 0.0, 0.85, 0.02, 0, 1.05)]),
        (0.90, [('Rock_09', 0.025, 0.25, 0.0, -1, 0.9), ('Rock_08', 0.19, 0.30, 0.02, 0, 1.15), ('Rock_06', 0.03, 0.80, 0.02, -2, 1.1), ('Rock_03', 0.055, 0.70, 0.10, -7, 0.9)]),
    ],
    'FenceWood': [
        (0.80, [('FenceWood_01', 0.018, 0.40, 0.0, 0, 0.95), ('FenceWood_03', 0.150, 0.55, 0.17, -4, 1.0)]),
        (0.85, [('FenceWood_05', 0.090, 0.55, 0.0, 0, 0.95), ('FenceWood_04', 0.148, 0.60, 0.21, -5, 0.95), ('FenceWood_03', 0.153, 0.45, 0.10, -4, 0.9), ('FenceWood_01', 0.018, 0.25, 0.0, -4, 1.1)]),
        (0.80, [('FenceWood_03', 0.153, 0.55, 0.0, 0, 0.8), ('FenceWood_01', 0.018, 0.20, 0.13, -3, 1.2), ('FenceWood_04', 0.148, 0.50, 0.30, -5, 1.1)]),
    ],
    'Stump': [
        (1.05, [('Stump_01', 0.018, 0.80, 0.0, 0, 0.95), ('Stump_04', 0.455, 0.50, 0.28, -5, 0.85)]),
        (1.05, [('Stump_03', 0.300, 0.65, 0.0, 0, 1.0), ('Stump_05', 0.16, 0.45, 0.22, -5, 1.0), ('Stump_04', 0.455, 0.60, 0.40, -7, 0.8)]),
        (1.00, [('Stump_02', 0.290, 0.45, 0.0, 0, 0.8), ('Stump_05', 0.290, 0.35, 0.13, -3, 0.9), ('Stump_04', 0.455, 0.50, 0.34, -6, 0.9)]),
    ],
    'ScrapMetal': [
        (1.05, [('ScrapMetal_06', 0.0, 0.95, 0.0, 0, 1.0), ('ScrapMetal_01', 0.08, 0.60, 0.30, -7, 0.9)]),
        (1.00, [('ScrapMetal_04', 0.0, 0.85, 0.0, 0, 0.95), ('ScrapMetal_07', 0.02, 0.50, 0.42, -5, 0.9)]),
        (1.10, [('ScrapMetal_03', 0.300, 0.40, 0.0, 0, 0.9), ('ScrapMetal_05', 0.075, 0.75, 0.02, -2, 1.1), ('ScrapMetal_07', 0.02, 0.50, 0.38, -3, 1.0)]),
    ],
    # cracks of single takes placed one by one over a dry crunch (Stalks_06)
    'Stalks': [
        (1.00, [('Stalks_06', 0.055, 0.90, 0.0, -1, 0.9), ('Stalks_05', 0.105, 0.20, 0.0, 0, 0.8), ('Stalks_02', 0.290, 0.12, 0.21, -1, 0.75), ('Stalks_03', 0.143, 0.15, 0.36, -3, 0.8)]),
        (0.95, [('Stalks_07', 0.0, 0.35, 0.0, 0, 0.85), ('Stalks_06', 0.225, 0.75, 0.03, -2, 0.85), ('Stalks_05', 0.155, 0.15, 0.27, -1, 0.7), ('Stalks_01', 0.428, 0.10, 0.42, -3, 0.65), ('Stalks_03', 0.104, 0.30, 0.52, -4, 0.8)]),
        (0.95, [('Stalks_03', 0.055, 0.50, 0.0, 0, 0.8), ('Stalks_06', 0.480, 0.50, 0.05, -2, 0.75), ('Stalks_04', 0.381, 0.12, 0.33, -2, 0.75), ('Stalks_07', 0.0, 0.40, 0.50, -3, 0.75), ('Stalks_06', 0.055, 0.30, 0.55, -5, 0.8)]),
    ],
    # low rattle (Reeds_05) and swish (Reeds_02) under hollow cracks; Reeds_06 is one faint press into mud near the end
    'Reeds': [
        (1.50, [('Reeds_05', 0.0, 0.85, 0.0, -3, 1.05), ('Reeds_02', 0.190, 1.35, 0.0, 1, 0.9), ('Reeds_03', 0.118, 1.10, 0.12, -2, 0.85), ('Reeds_02', 0.850, 0.60, 0.70, 0, 0.75), ('Reeds_06', 0.328, 0.20, 1.12, -15, 0.9)]),
        (1.45, [('Reeds_03', 0.026, 1.25, 0.0, 0, 0.9), ('Reeds_02', 0.190, 1.30, 0.0, 0, 0.95), ('Reeds_01', 0.590, 0.50, 0.33, -2, 0.85), ('Reeds_05', 0.170, 0.60, 0.60, -4, 0.95), ('Reeds_02', 0.980, 0.48, 0.80, -1, 0.75)]),
        (1.50, [('Reeds_05', 0.172, 0.70, 0.0, -1, 1.0), ('Reeds_02', 0.230, 1.20, 0.0, 1, 0.8), ('Reeds_04', 0.380, 1.00, 0.16, -2, 0.8), ('Reeds_03', 0.725, 0.55, 0.62, -3, 0.8), ('Reeds_02', 0.700, 0.60, 0.65, 0, 0.85), ('Reeds_06', 0.265, 0.25, 1.10, -15, 0.9)]),
    ],
    'Twigs': [
        (0.55, [('Twigs_03', 0.019, 0.25, 0.0, 0, 0.8), ('Twigs_01', 0.222, 0.25, 0.12, -1, 0.8), ('Twigs_02', 0.357, 0.10, 0.28, -3, 0.8), ('Twigs_01', 0.180, 0.20, 0.32, -5, 0.9)]),
        (0.55, [('Twigs_01', 0.222, 0.30, 0.0, 0, 0.75), ('Twigs_02', 0.357, 0.10, 0.07, -2, 0.85), ('Twigs_03', 0.020, 0.20, 0.20, -2, 0.85), ('Twigs_01', 0.294, 0.15, 0.38, -5, 0.9)]),
        (0.55, [('Twigs_02', 0.357, 0.10, 0.0, 0, 0.8), ('Twigs_03', 0.058, 0.20, 0.06, -1, 0.75), ('Twigs_01', 0.180, 0.28, 0.16, -1, 0.85), ('Twigs_03', 0.019, 0.12, 0.40, -6, 0.9)]),
    ],
    'Leaves': [
        (0.70, [('Leaves_03', 0.0, 0.60, 0.0, 0, 0.8), ('Leaves_04', 0.176, 0.30, 0.05, -4, 0.8)]),
        (0.70, [('Leaves_02', 0.112, 0.50, 0.0, 0, 0.75), ('Leaves_04', 0.176, 0.25, 0.0, -2, 0.9)]),
        (0.65, [('Leaves_04', 0.176, 0.30, 0.0, 0, 0.75), ('Leaves_03', 0.063, 0.50, 0.03, -1, 0.7), ('Leaves_02', 0.200, 0.40, 0.15, -4, 0.7)]),
    ],
    'Tumbleweed': [
        (0.65, [('Tumbleweed_04', 0.044, 0.60, 0.0, 0, 1.0), ('Tumbleweed_03', 0.025, 0.35, 0.0, -4, 1.1)]),
        (0.70, [('Tumbleweed_03', 0.024, 0.76, 0.0, -1, 1.15), ('Tumbleweed_01', 0.262, 0.40, 0.03, 0, 1.05), ('Tumbleweed_04', 0.200, 0.45, 0.22, -3, 1.1)]),
        (0.60, [('Tumbleweed_01', 0.265, 0.40, 0.0, 0, 1.0), ('Tumbleweed_02', 0.210, 0.40, 0.03, -4, 1.0), ('Tumbleweed_04', 0.336, 0.40, 0.10, -1, 1.0)]),
    ],
}


def layer(take, start, length, pitch, hp, tame=False):
    signal = fa.load(f'{RAW}{take}.mp3')
    for line in HUM_HZ:
        signal = fa.bell(signal, line, -18.0, 0.2)
    signal = fa.highpass(signal, hp / pitch, 4)
    signal = fa.cut(signal, start, length, 0.001, min(0.12, 0.4 * length))
    signal = fa.resample(signal, pitch) if pitch != 1.0 else signal
    signal = signal * fa.gain(LAYER_LUFS - fa.loudness(signal, 0.1))
    if tame:
        signal, _ = limit(signal, fa.gain(LAYER_LUFS + CLICK_DB), 0.0005, 0.004)
        signal = signal * fa.gain(LAYER_LUFS - fa.loudness(signal, 0.1))
    return signal


def limit(signal, ceiling, look_ahead=0.0015, release=0.03):
    """Look-ahead peak limiter -> (signal, largest gain reduction in dB). Transients keep their shape better than clipped."""
    need = np.minimum(1.0, ceiling / np.maximum(np.abs(signal), 1e-9))
    size = int(look_ahead * RATE)
    padded = np.concatenate([need, np.ones(size)])
    held = np.lib.stride_tricks.sliding_window_view(padded, size + 1).min(axis=1)
    out, state, back = np.empty_like(held), 1.0, 1.0 - np.exp(-1.0 / (release * RATE))
    for i, value in enumerate(held):
        state = value if value < state else state + (value - state) * back
        out[i] = state
    return signal * out, -fa.db(out.min())


def level_wave(signal):
    ceiling, reduction = fa.gain(CEILING_DB), 0.0
    for _ in range(6):
        signal = signal * fa.gain(TARGET_LUFS - fa.loudness(signal))
        signal, step = limit(signal, ceiling)
        reduction += step
    return signal, reduction


def build(group, index):
    hp, shelf_db, _, _ = STYLE[group]
    seconds, layers = RECIPES[group][index]
    out = fa.mix(seconds + 0.1, [(layer(t, a, n, p, hp, group in PLANTS), s, g) for t, a, n, s, g, p in layers])
    out = fa.highpass(out, hp, 4)
    if shelf_db:
        out = fa.shelf(out, 7000.0, shelf_db)
    out = fa.trim_to_onset(out, 0.002)[:int(seconds * RATE)]
    out = out[:np.nonzero(np.abs(out) > np.abs(out).max() * fa.gain(-52.0))[0][-1] + 1]      # no silent tail
    out = fa.fade(out, 0.0, 0.03)
    return level_wave(fa.fade(out, 0.001, 0.15))


def hum_db(signal, line):
    """Level at `line` (+-8 Hz) over its neighbours (25-70 Hz away) in the second half of the sound, where a hum shows."""
    tail = signal[len(signal) // 2:]
    power = np.abs(np.fft.rfft(tail * np.hanning(len(tail)), 1 << 16)) ** 2
    away = np.abs(np.fft.rfftfreq(1 << 16, 1.0 / RATE) - line)
    return 10.0 * np.log10(power[away < 8].mean() / power[(away > 25) & (away < 70)].mean())


def row_loudness(group, step=0.45, hits=10):
    """In-game loudness of `hits` crushes `step` s apart (a tank in a field): Berlin's ten chairs read -17.7."""
    waves = [fa.load(f'{WAV}S_KU_Crush_{group}_{i}.wav') for i in (1, 2, 3)]
    layers = [(waves[i % 3] * CUE_VOLUME[group] * MODULATOR_MID, 0.1 + step * i, 0.0) for i in range(hits)]
    return round(float(fa.loudness(fa.mix(step * hits + 2.0, layers))), 1)


def patches_loudness(group, patches=3, seconds=3.0, step=0.45):
    """In-game loudness of one vehicle in `patches` overlapping patches, each replaying the cue every `step` s for `seconds`:
    the louder of all patches at once and evenly staggered. Two patches never play the same wave at the same moment here;
    concurrency (SC_Collapse) is ignored, so the game can only be quieter."""
    waves = [fa.load(f'{WAV}S_KU_Crush_{group}_{i}.wav') for i in (1, 2, 3)]
    loudest = -99.0
    for shift in (0.0, step / patches):
        layers = [(waves[(hit + patch) % 3] * CUE_VOLUME[group] * MODULATOR_MID, 0.1 + step * hit + shift * patch, 0.0)
                  for hit in range(int(np.ceil(seconds / step))) for patch in range(patches)]
        loudest = max(loudest, float(fa.loudness(fa.mix(seconds + 3.0, layers))))
    return round(loudest, 1)


def texture(signal):
    """-> (cracks per second, longest near-silence in ms): how a crunch differs from single snaps in numbers."""
    env = look.envelope_db(signal, 0.003)
    cracks, floor, armed = 0, env[0], True
    for value in env:
        floor = min(floor, value)
        if armed and value > -25.0 and value > floor + 8.0:
            cracks, armed, top = cracks + 1, False, value
        if not armed:
            top = max(top, value)
            if value < top - 8.0:
                armed, floor = True, value
    loud = np.nonzero(look.envelope_db(signal, 0.01) > -45.0)[0]
    return round(cracks / (len(signal) / RATE), 1), int(np.diff(loud).max()) - 1 if len(loud) > 1 else 0


def check(group, info):
    _, _, max_attack, (low, high) = STYLE[group]
    bad = []
    if info['onset_ms'] > 15.0:
        bad.append('onset')
    if info['attack_ms'] > max_attack:
        bad.append('attack')
    if not low <= info['seconds'] <= high:
        bad.append('length')
    if abs(info['lufs_m'] - TARGET_LUFS) > 0.3:
        bad.append('loudness')
    if info['peak_db'] > -0.8:
        bad.append('peak')
    if max(info['hum_db']) > HUM_MAX_DB:
        bad.append('hum')
    if group in PLANTS and info['gap_ms'] > GAP_MAX_MS:
        bad.append('gap')
    return bad


def main():
    os.makedirs(WAV, exist_ok=True)
    stats, failed, waves = {}, 0, 0
    for group in RECIPES:
        for index in range(3):
            name = f'S_KU_Crush_{group}_{index + 1}'
            signal, reduction = build(group, index)
            fa.save(WAV + name + '.wav', signal)
            info = {k: (v if isinstance(v, int) else float(v)) for k, v in look.measure(fa.load(WAV + name + '.wav')).items()}
            info['limited_db'] = round(float(reduction), 1)
            info['in_game_lufs_m'] = round(info['lufs_m'] + float(fa.db(CUE_VOLUME[group] * MODULATOR_MID)), 1)
            info['in_game_energy_db'] = round(info['energy_db'] + float(fa.db(CUE_VOLUME[group] * MODULATOR_MID)), 1)
            info['hum_db'] = [round(float(hum_db(signal, line)), 1) for line in HUM_HZ]
            info['cracks_per_s'], info['gap_ms'] = texture(signal)
            info['failed'] = check(group, info)
            failed += bool(info['failed'])
            waves += 1
            stats[name] = info
            print(f'{name:26s}', ' '.join(f'{k}={info[k]}' for k in ('seconds', 'onset_ms', 'attack_ms', 'centroid_hz', 'crest_db', 'peak_db', 'lufs_m', 'energy_db', 'tone', 'tone_hz', 'limited_db', 'hum_db', 'cracks_per_s', 'gap_ms', 'failed')))
    for group in RECIPES:
        stats['row_' + group] = row_loudness(group)
        print('ten in a row,', group, stats['row_' + group], 'LUFS')
    for group in PLANTS:
        stats['patches_' + group] = patches_loudness(group)
        verdict = 'ok' if stats['patches_' + group] <= stats['row_Wheat'] else 'LOUDER THAN WHEAT'
        failed += verdict != 'ok'
        print('three patches,', group, stats['patches_' + group], 'LUFS, wheat field', stats['row_Wheat'], verdict)
    with open(look.ROOT + 'build_stats.json', 'w', encoding='utf-8') as handle:
        json.dump(stats, handle, indent=1)
    print('waves', waves, 'failed', failed)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
