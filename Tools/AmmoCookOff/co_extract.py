"""Ammo cook-off candidates, step 1: pull source waves out of WARFARE_SOUNDS .uasset files (read-only, no editor).

  python co_extract.py

An editor SoundWave keeps its imported file as a raw RIFF/WAVE bulk block inside the .uasset; this copies that block
to Saved/AmmoCookOff/src/<name>.wav. Nothing in Content is modified.
"""
import glob
import os
import re
import struct

ROOT = 'D:/UE5Projects/RTS_Survival/'
OUT = ROOT + 'Saved/AmmoCookOff/src/'
PATTERNS = [
    'fire_burning_flames_crackle_loop_*', 'fuse_burning_bomb_dynamite_loop_01', 'gas_leak_0*_loop',
    'gas_leak_*_burst_*', 'gas_*_flame_ignite_*', 'explosion_small_*', 'explosion_large_no_tail_*',
    'explosion_med_long_tail_*', 'explosion_deep_low_*', 'background_gas_air_vent_hiss_loop_*',
    'bullet_impact_metal_heavy_*', 'bullet_shell_bounce_metal1_*', 'bullet_shell_bounce_metal2_*',
    'gun_rifle_shot_0*', 'gun_pistol_shot_0*', 'gun_semi_auto_rifle_shot_0*', 'gun_submachine_auto_shot_0*',
    'bullet_flyby_0*', 'bullet_flyby_fast_0*', 'cinematic_deep_bass_rumble_*', 'fire_making_grind_stone_flint_spark_0*',
    'glass_smashable_debris_fall_*', 'background_steam_boiler_room_loop_*',
]


def extract(path):
    b = open(path, 'rb').read()
    for m in re.finditer(b'RIFF', b):
        size = struct.unpack('<I', b[m.start() + 4:m.start() + 8])[0]
        if b[m.start() + 8:m.start() + 12] == b'WAVE' and m.start() + 8 + size <= len(b):
            return b[m.start():m.start() + 8 + size]
    return None


os.makedirs(OUT, exist_ok=True)
done, failed = 0, []
for pat in PATTERNS:
    for p in glob.glob(ROOT + 'Content/WARFARE_SOUNDS/**/' + pat + '.uasset', recursive=True):
        name = os.path.basename(p)[:-7]
        data = extract(p)
        if data is None:
            failed.append(name)
            continue
        open(OUT + name + '.wav', 'wb').write(data)
        done += 1
print('extracted', done, 'failed', failed)
