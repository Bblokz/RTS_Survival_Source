"""Turns the RTS_FREEZE lines of a -RTSFreezeStacks run (RTSFreezeSampler.cpp) into function names.
usage: read_freeze_stacks.py <game log> <exe, with its pdb beside it> [clock from, e.g. 05.53.30] [clock to]
Prints per frozen frame and thread the distinct stacks, innermost first, with how often each was seen.
For a -RTSStackEveryMs=<N> run it prints instead, per 5 minutes, the share of game-thread samples inside each function."""
import collections
import re
import subprocess
import sys

log, exe = sys.argv[1:3]
start, end = (sys.argv[3:5] + ["", "~"][len(sys.argv[3:5]):]) if len(sys.argv) > 3 else ("", "~")
rows = []
for line in open(log, encoding="utf-8", errors="replace"):
    hit = re.search(r"-(\d\d\.\d\d\.\d\d):\d+\].*(RTS_FREEZE|RTS_STACK) frame=(\d+) ms=(\d+) thread=(\S+) stack=(\S*)", line)
    if hit and start <= hit[1] <= end:
        rows.append((hit[1], int(hit[3]), int(hit[4]), hit[5], [int(a, 16) for a in hit[6].split(",") if a], hit[2]))
# Offsets beyond the exe belong to system or driver files.
offsets = sorted({a for row in rows for a in row[4] if a < 1 << 30})
folder = exe.replace("\\", "/").rsplit("/", 1)[0]
names = {}
for part in (offsets[i:i + 300] for i in range(0, len(offsets), 300)):
    script = "\n".join(f'.printf "@@{a:x} %y\\n", ${{base}}+0x{a:x}' for a in part)
    first = subprocess.run(["cdbX64", "-z", exe, "-y", folder, "-c", "lm1m; lm; q"], capture_output=True, text=True).stdout \
        if not names else ""
    if first:
        base = re.search(r"([0-9a-f]{8}`[0-9a-f]{8}) [0-9a-f]{8}`[0-9a-f]{8} +RTS_", first)[1].replace("`", "")
    with open("freeze_symbols.cdb", "w") as handle:
        handle.write(script.replace("${base}", "0x" + base) + "\nq\n")
    out = subprocess.run(["cdbX64", "-z", exe, "-y", folder, "-cf", "freeze_symbols.cdb"], capture_output=True, text=True).stdout
    names.update({int(a, 16): re.sub(r"^\S+?!", "", n).split(" (")[0] for a, n in re.findall(r"@@([0-9a-f]+) (.*)", out)})
profile = [row for row in rows if row[5] == "RTS_STACK" and row[3] == "GameThread"]
if profile:
    windows = collections.OrderedDict()
    for clock, _, _, _, stack, _ in profile:
        hour, minute, _ = clock.split(".")
        window = windows.setdefault(f"{hour}.{int(minute) // 5 * 5:02d}", [0, collections.Counter()])
        window[0] += 1
        window[1].update({names.get(a, "system") for a in stack})
    labels = list(windows)
    share = {name: [100 * windows[w][1][name] / windows[w][0] for w in labels]
             for name in set().union(*(w[1] for w in windows.values()))}
    print("samples ", "  ".join(f"{w}={windows[w][0]}" for w in labels))
    # The functions that take a noticeable share somewhere, those that grew most first.
    for name, shares in sorted(share.items(), key=lambda item: item[1][0] - max(item[1]))[:90]:
        if max(shares) >= 2:
            print(" ".join(f"{s:5.1f}" for s in shares), name[:150])
frames = collections.OrderedDict()
for clock, frame, ms, thread, stack, tag in rows:
    if tag != "RTS_FREEZE":
        continue
    entry = frames.setdefault((frame, thread), [clock, ms, collections.Counter()])
    entry[1] = max(entry[1], ms)
    entry[2][" < ".join(names.get(a, "system") for a in stack[:26])] += 1
for (frame, thread), (clock, ms, stacks) in frames.items():
    print(f"\n{clock} frame {frame} at least {ms} ms, {thread}")
    for text, count in stacks.most_common(4):
        print(f"  {count}x {re.sub(r'(system < )+', 'system < ', text)}")
