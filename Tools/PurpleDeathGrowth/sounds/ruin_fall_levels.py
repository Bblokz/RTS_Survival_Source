"""How loud and how long the sounds of a falling ruin are at the volume the game plays them, before distance.

    python ruin_fall_levels.py        table of every recording in the three sets of ruin_fall_build.py and what they stand beside

Recordings: Saved/Paris/death2/sound/falls/wav (falls/dump.py exports them, read only). A cue without its own number plays at 0.75,
and the engine lays both channels of a stereo recording over each other at one point: that makes it up to 6 dB louder than its file.
"""
import functools
import glob

import numpy as np
import soundfile
from scipy import signal

import pd_danger as d

SR = 48000
WAV = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/sound/falls/wav/"
CUE = 0.75
STONE, RUBBLE, MEDIUM, LARGE = "S_SmallStoneObj_Collapse_?", "Explosion_City_Fast_Medium_Soft-0?", "MediumConcreteBuildingCollapse_?", "LargeConcreteBuildingCollapse_?"
TRICKLE = "S_BerlinSpot_RubbleTrickle"
ROWS = [("small crack", "Sound_Stone", 1.27 * 0.75), ("small impact", STONE, CUE * 0.75), ("medium crack", RUBBLE, CUE * 0.85), ("medium impact", MEDIUM, CUE * 0.85),
        ("medium trickle", TRICKLE, 0.85), ("large crack", RUBBLE, CUE), ("large falling", STONE, CUE), ("large impact", LARGE, CUE), ("large trickle", TRICKLE, 1.0),
        ("eaten: strain", "S_PD_RuinStrains*", 1.0), ("tank gun 7.5 cm", "S_StuG_Hetzer_L48_?", 1.2 * 0.97), ("Berlin trickle", TRICKLE, 1.0)]


@functools.lru_cache(maxsize=None)
def heard(path):
    """Mono at 48 kHz as it leaves a point in the world: the channels are added, not averaged."""
    x, rate = soundfile.read(path, always_2d=True)
    x = x.sum(axis=1)
    return x if rate == SR else signal.resample_poly(x, SR // np.gcd(rate, SR), rate // np.gcd(rate, SR))


def files(pattern):
    found = sorted(glob.glob(WAV + pattern + ".wav"))
    assert found, pattern
    return found


def curve(x, size=0.1):
    """Loudness in steps of 0.1 s, in LUFS."""
    m = int(size * SR)
    y = d.weighted(np.pad(x, (0, m)))
    return -0.691 + 10 * np.log10((y[: len(y) // m * m].reshape(-1, m) ** 2).mean(axis=1) + 1e-12)


def main():
    print("%-16s %-36s %6s %8s %6s %7s %7s  %s" % ("what", "recording", "length", "loudest", "peak", "at s", "-20 dB", "loudness after 0.5 1 1.5 2 2.5 3 4 5 s"))
    for what, pattern, volume in ROWS:
        for path in files(pattern):
            x = heard(path) * volume
            c = curve(x)
            top = int(c.argmax())
            quiet = np.nonzero(c[top:] > c[top] - 20)[0][-1] + top
            later = " ".join("%4.0f" % c[int(s * 10)] if int(s * 10) < len(c) else "   ." for s in (0.5, 1, 1.5, 2, 2.5, 3, 4, 5))
            name = path.replace("\\", "/").split("/")[-1][:-4]
            print("%-16s %-36s %6.1f %8.1f %6.2f %7.1f %7.1f  %s" % (what, name, len(x) / SR, d.loudest(x), np.abs(x).max(), top / 10, quiet / 10, later))


if __name__ == "__main__":
    main()
