"""Read-only dump of every non-small-arms launch cue for the calibre loudness analysis.

Commandlet:
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -unattended -nullrhi -DisablePlugins=Fab
For each cue: cue volume, and the list of playback outcomes heard near the gun (20 m). Random picks one child,
Mixer plays all children at once, DistanceCrossFade keeps inputs audible at the probe distance, Modulator uses the mean
volume. Each outcome = list of simultaneous layers (wave, gain incl. SoundWave.Volume). Writes
Saved/LongRangeAudio/loudness/cues.json. Never saves.
"""
import json

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/'
PROBE_CM = 2000.0
MAX_OUTCOMES = 64
# LR_LOUD_ALL=1: also dump the small-arms cues (writes loudness/cues_all.json, leaves cues.json alone)
import os
INCLUDE_SMALL_ARMS = os.environ.get('LR_LOUD_ALL') == '1'
OUT_NAME = 'cues_all.json' if INCLUDE_SMALL_ARMS else 'cues.json'


def prop(o, n, d=None):
    try:
        return o.get_editor_property(n)
    except Exception:  # noqa: BLE001
        return d


def band_gain(d, dist):
    a, b = prop(d, 'fade_in_distance_start'), prop(d, 'fade_in_distance_end')
    c, e = prop(d, 'fade_out_distance_start'), prop(d, 'fade_out_distance_end')
    v = prop(d, 'volume', 1.0)
    if dist < a or dist > e:
        return 0.0
    g = 1.0
    if b > a and dist < b:
        g = (dist - a) / (b - a)
    if e > c and dist > c:
        g = min(g, (e - dist) / (e - c))
    return g * v


def wave_of(node):
    w = prop(node, 'sound_wave')
    if w is None:
        w = prop(node, 'sound_wave_asset_ptr')
    if w is not None and not isinstance(w, unreal.SoundWave):
        try:
            w = unreal.load_asset(str(w))
        except Exception:  # noqa: BLE001
            w = None
    return w


def walk(node, depth=0):
    """-> list of (weight, [(wave_path, gain), ...]) outcomes."""
    if node is None or depth > 30:
        return [(1.0, [])]
    cls = node.get_class().get_name()
    kids = list(prop(node, 'child_nodes', []) or [])
    if cls == 'SoundNodeWavePlayer':
        w = wave_of(node)
        if w is None:
            return [(1.0, [])]
        return [(1.0, [(w.get_path_name().split('.')[0], float(prop(w, 'volume', 1.0)))])]
    if cls == 'SoundNodeRandom':
        ws = list(prop(node, 'weights', []) or [])
        out = []
        for i, k in enumerate(kids):
            wt = ws[i] if i < len(ws) else 1.0
            if wt <= 0:
                continue
            for w, layers in walk(k, depth + 1):
                out.append((w * wt, layers))
        tot = sum(w for w, _ in out) or 1.0
        return [(w / tot, l) for w, l in out]
    if cls in ('SoundNodeMixer', 'SoundNodeDistanceCrossFade'):
        if cls == 'SoundNodeMixer':
            vols = list(prop(node, 'input_volume', []) or [])
            gains = [vols[i] if i < len(vols) else 1.0 for i in range(len(kids))]
        else:
            data = list(prop(node, 'cross_fade_input', []) or [])
            gains = [band_gain(data[i], PROBE_CM) if i < len(data) else 1.0 for i in range(len(kids))]
        combos = [(1.0, [])]
        for k, g in zip(kids, gains):
            if g <= 0:
                continue
            sub = walk(k, depth + 1)
            nxt = []
            for w0, l0 in combos:
                for w1, l1 in sub:
                    nxt.append((w0 * w1, l0 + [(p, gg * g) for p, gg in l1]))
            nxt.sort(key=lambda t: -t[0])
            combos = nxt[:MAX_OUTCOMES]
        tot = sum(w for w, _ in combos) or 1.0
        return [(w / tot, l) for w, l in combos]
    if cls == 'SoundNodeModulator':
        v = 0.5 * (prop(node, 'volume_min', 1.0) + prop(node, 'volume_max', 1.0))
        return [(w, [(p, g * v) for p, g in l]) for k in kids for w, l in walk(k, depth + 1)] or [(1.0, [])]
    if cls == 'SoundNodeAttenuation' or True:
        out = []
        for k in kids:
            out += walk(k, depth + 1)
        return out or [(1.0, [])]


def main():
    cat = json.load(open(ROOT + 'rollout/catalog.json'))
    cat = cat if isinstance(cat, list) else list(cat.values())
    res = {}
    for c in cat:
        if c['cls'] == 'SmallArms' and not INCLUDE_SMALL_ARMS:
            continue
        cue = unreal.load_asset(c['cue'].split('.')[0])
        if cue is None:
            res[c['id']] = dict(error='missing')
            continue
        sc = prop(cue, 'sound_class_object')
        res[c['id']] = dict(cue=c['cue'], cls=c['cls'], volume=float(prop(cue, 'volume_multiplier', 1.0)),
                            sound_class=sc.get_name() if sc else None,
                            outcomes=walk(prop(cue, 'first_node')))
    import os
    os.makedirs(ROOT + 'loudness', exist_ok=True)
    json.dump(res, open(ROOT + 'loudness/' + OUT_NAME, 'w'), indent=1)
    unreal.log_warning('LR_LOUD dumped %d cues' % len(res))


main()
