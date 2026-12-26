"""Reads the log of "run.sh play": how far each beat was off from the visible one, and which single sounds played.

usage: read_play.py <log>
"Off" is the time to the nearest beat, plus = the sound is ahead. The first report of a voice is skipped: the engine
answers 0 until the wave is loaded.
"""
import re
import sys

WARNING, NEST, HEART = (24.0, 10), (20.0, 7), (25.0, 7)  # seconds of the loop, beats in it
voices, cues, opened = [], [], set()
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    m = re.search(r"PD_SCRIPT ([\d.]+) (nest|heart) (\S+)", line)
    if m:
        opened.add(m.group(3))
    m = re.search(r"PD_BEAT (\S+) heard ([\d.]+) wanted ([\d.]+) s, pitch ([\d.]+)", line)
    if m:
        name, (heard, wanted, pitch) = m.group(1), (float(v) for v in m.groups()[1:])
        kind = HEART if name.startswith("Heart") else NEST if name in opened else WARNING
        if not voices or voices[-1][:2] != (name, kind):
            voices.append((name, kind, []))
        period = kind[0] / kind[1]
        voices[-1][2].append(((heard - wanted + period / 2) % period - period / 2, pitch))
    m = re.search(r"PD_CUE (\S+)", line)
    if m:
        cues.append(m.group(1))
for name, kind, seen in voices:
    seen = seen[1:]
    if not seen:
        continue
    words = {WARNING: "warning", NEST: "nest beat", HEART: "heart beat"}[kind]
    in_step = next((i for i in range(len(seen)) if all(abs(o) < 0.1 for o, _p in seen[i:])), None)
    late = [o for o, _p in seen[in_step:]] if in_step is not None else []
    print("%s %s: %d reports, first %.3f s off, last %.3f; pitch %.3f to %.3f; %s" % (
        name, words, len(seen), seen[0][0], seen[-1][0], min(p for _o, p in seen), max(p for _o, p in seen),
        "within 0.1 s from report %d on (%.3f to %.3f)" % (in_step, min(late), max(late)) if late else "NEVER settled within 0.1 s"))
print("single sounds:", ", ".join(cues))
