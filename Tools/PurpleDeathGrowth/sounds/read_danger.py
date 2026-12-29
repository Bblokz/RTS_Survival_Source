"""Says from a log of a match whether every sound came at the right moment.

    python read_danger.py <log> [log of the guest]

Needs -LogCmds="LogPurpleDeathSound Verbose". All times are growth time: the moment of the event = time of the call minus its age.
"""
import collections
import os
import re
import sys
import wave

CUE = re.compile(r"PD_CUE S_(?:PD_|PurpleDeath_)(\w+?)(?:_T(\d))? at V\(X=(-?[\d.]+), Y=(-?[\d.]+), Z=(-?[\d.]+)\), growth time ([\d.]+)(?:, age ([\d.]+))?")
# first cue, what must follow, after how many seconds
PAIRS = [("%s_Warning" % s, "%s_BreakOut" % s, {"Lancet": 0.8, "Tusk": 2.5}.get(s, 1.5)) for s in ("Lancet", "Tusk", "Scythe", "Quill")] + [("%s_WindUp" % s, "%s_Strike" % s, 1.2) for s in ("Scythe", "Quill")] + [("Tusk_WindUp", "Tusk_Warning", 1.0)]


def read(path):
    rows = []
    for line in open(path, encoding="utf8", errors="replace"):
        m = CUE.search(line)
        if m:
            age = float(m[7] or 0)
            rows.append(dict(cue=m[1], take=int(m[2] or 1), at=(float(m[3]), float(m[4])), heard=float(m[6]), time=float(m[6]) - age, age=age))
    return rows


def near(a, b, cm=300):
    return (a["at"][0] - b["at"][0]) ** 2 + (a["at"][1] - b["at"][1]) ** 2 < cm * cm


def seconds(row, folder=os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../../Saved/Paris/death2/sound/audio")):
    path = "%s/S_PD_%s%s.wav" % (folder, row["cue"], "" if row["take"] < 2 else "_T%d" % row["take"])
    if not os.path.exists(path):
        return 0.0                                                      # the six old voices are not counted
    with wave.open(path) as w:
        return w.getnframes() / w.getframerate()


def at_once(rows):
    """How long how many of the single sounds play together. A sound whose voice was taken counts to its end: an upper bound."""
    edges = sorted([(r["heard"], 1) for r in rows if seconds(r)] + [(r["heard"] + seconds(r) - r["age"], -1) for r in rows if seconds(r)], key=lambda e: (e[0], e[1]))
    held, now, last = collections.Counter(), 0, 0.0
    for time, step in edges:
        held[now] += time - last
        now, last = now + step, time
    total = sum(held.values())
    return "at once: " + "  ".join("%d %.0f %%" % (n, 100 * held[n] / total) for n in sorted(held)) if total else "at once: none"


def main():
    rows = read(sys.argv[1])
    counts = collections.Counter(r["cue"] for r in rows)
    print("cues:", "  ".join("%s %d" % c for c in sorted(counts.items())))
    if rows:
        print("latest start after the event: %.2f s" % max(r["age"] for r in rows))
    print(at_once(rows))
    for first, then, wanted in PAIRS:
        gaps = []
        for a in rows:
            if a["cue"] == first:
                gaps += [min((b["time"] - a["time"] for b in rows if b["cue"] == then and near(a, b) and 0 < b["time"] - a["time"] < 4), default=None)]
        good = [g for g in gaps if g is not None]
        if gaps:
            print("%-16s -> %-16s wanted %.2f s, got %s, without the second %d of %d" % (first, then, wanted, "%.2f to %.2f" % (min(good), max(good)) if good else "-", len(gaps) - len(good), len(gaps)))
    if len(sys.argv) > 2:
        other = read(sys.argv[2])
        same = [(a, min((b for b in other if b["cue"] == a["cue"] and near(a, b) and abs(a["time"] - b["time"]) < 1.0), key=lambda b: abs(a["time"] - b["time"]), default=None)) for a in rows]
        found = [(a, b) for a, b in same if b]
        print("guest: %d of %d cues also there, %d with another take, largest difference in event time %.2f s"
              % (len(found), len(rows), sum(a["take"] != b["take"] for a, b in found), max((abs(a["time"] - b["time"]) for a, b in found), default=0)))


main()
