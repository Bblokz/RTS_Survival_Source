"""One file to listen to, with a text that gives the times. It makes no sound itself and writes into Saved/Paris/death2/sound/:

    python pd_listen.py        purple_death_sounds.mp3 and .txt: every sound once, at most two minutes
    python pd_listen.py all    purple_death_sounds_all.mp3 and .txt: every take, longer loops (4 to 5 minutes)
"""
import os
import subprocess
import sys

import numpy as np
import soundfile

import pd_danger as d

SR = 48000
HOME = os.path.dirname(os.path.dirname(d.OUT)) + "/"
ALL = sys.argv[1:] == ["all"]
LOOP_SECONDS, GAP, LONGEST = (14, 1.0, 600) if ALL else (5, 0.4, 120)
JOINED = ("Tusk_WindUp", "Tusk_Warning")     # these run into the next sound without a gap, as in the game
TEXT = {
    "Lancet_Warning": "Lancet, warning under the ground: quick dry ticks, faster and faster", "Lancet_BreakOut": "Lancet, thorns break out", "Lancet_Strike": "Lancet, pierces flesh",
    "Tusk_WindUp": "Tusk, the second before the knocks: a low creak",
    "Tusk_Warning": "Tusk, warning: three heavy knocks against stone", "Tusk_BreakOut": "Tusk, breaks out", "Tusk_Strike": "Tusk, rams a hull", "Tusk_Hurt": "Tusk, is hit", "Tusk_Death": "Tusk, dies",
    "Scythe_Warning": "Scythe, warning: a creak that climbs", "Scythe_BreakOut": "Scythe, breaks out", "Scythe_WindUp": "Scythe, draws back; stillness before the blow", "Scythe_Strike": "Scythe, swings",
    "Scythe_Hurt": "Scythe, is hit", "Scythe_Death": "Scythe, dies",
    "Quill_Warning": "Quill, warning: a rattle in fits, with hissing", "Quill_BreakOut": "Quill, breaks out", "Quill_WindUp": "Quill, bristles rise", "Quill_Strike": "Quill, throws", "Quill_Hurt": "Quill, is hit",
    "Quill_Death": "Quill, dies",
    "Cord": "Root cord, one pull with each beat of the nest (loop)", "CordSnap": "Root cord is cut, the nest feels it",
    "NestShielded": "Nest is hit while its roots protect it: did little", "NestWound": "Nest without roots is hit: hurt",
    "NestClench": "Nest falls below half its health: it cramps", "NestClenchDeep": "Nest falls below a quarter: it cramps, deeper and longer",
    "RuinWrapped": "Ruin, the slime closes round it", "RuinGnaw": "Ruin, is being eaten (loop)", "RuinStrains": "Ruin, the last four seconds before a part falls",
    "VehicleCaught": "Vehicle, the slime takes hold (10 %)", "VehicleClimb": "Vehicle, slime climbs the hull (loop)", "VehicleGroan": "Vehicle, hull and engine strain (60 %)", "VehicleTaken": "Vehicle, swallowed",
    "VehicleFreed": "Vehicle, breaks free",
    "Breath": "Cover, breathing (loop, most of it is silence)", "Call_1": "Cover, distant call, small growth", "Call_2": "Cover, distant call, larger growth", "Call_3": "Cover, distant call, very large growth",
}


def loop_part(x):
    """The loudest stretch of a loop, so that a breath with long silences is heard at all."""
    size, step = LOOP_SECONDS * SR, SR // 4
    if ALL or len(x) <= size:
        return d.k.fade(x[:size], 0.02, 1.0)
    power = np.concatenate([[0.0], np.cumsum(np.square(x if x.ndim == 1 else x.mean(axis=1)))])
    start = max(range(0, len(x) - size + 1, step), key=lambda i: power[i + size] - power[i])
    return d.k.fade(x[start: start + size].copy(), 0.05, 0.5)


def main():
    missing = [n for n in d.SOUNDS if n not in TEXT]
    assert not missing, missing
    parts, lines, at = [], ["Purple Death, new sounds. Loudness between them is as in the game; without distance and mixing.", ""], 0.0
    gap = np.zeros(int(GAP * SR))
    entries = [(n, "S_PD_" + n, TEXT[n]) for n in TEXT]
    others = [(n, "S_PD_%s_T%d" % (n, t), "%s, take %d" % (TEXT[n].split(":")[0], t)) for n in TEXT for t in range(2, d.SOUNDS[n][3] + 1)]
    for group, title in ((entries, None), (others if ALL else [], "Other takes of the same sounds")):
        if title and group:
            lines += ["", title]
        for name, file, text in group:
            x = soundfile.read(d.OUT + file + ".wav")[0]
            if d.SOUNDS[name][1]:
                x = loop_part(x)
            lines.append("%d:%04.1f  %-26s %s" % (int(at // 60), at % 60, file, text))
            parts.append(x)
            at += len(x) / SR
            if ALL or name not in JOINED:
                parts.append(gap)
                at += GAP
    assert at <= LONGEST, "%.0f s is too long" % at
    target = HOME + "purple_death_sounds" + ("_all" if ALL else "")
    wave = target + ".wav"
    soundfile.write(wave, np.concatenate(parts), SR, subtype="PCM_16")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wave, "-b:a", "192k", target + ".mp3"], check=True)
    os.remove(wave)
    open(target + ".txt", "w", encoding="utf8").write("\n".join(lines) + "\n")
    print("\n".join(lines), "\nlength %.0f s" % at)


main()
