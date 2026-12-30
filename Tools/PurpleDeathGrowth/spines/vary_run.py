"""Nothing is left to chance in scripts/paris_men_run.txt, so every round would be the same fight: this writes one in which the squads come from other places. usage: python vary_run.py <round> <out.txt>"""
import os
import random
import sys

chance = random.Random(int(sys.argv[1]))                                     # the same round is the same fight with and without the setting
shifts, out = {}, []
for line in open(os.path.dirname(os.path.abspath(__file__)) + "/scripts/paris_men_run.txt").read().split("\n"):
    w = line.split(" ")
    if len(w) > 4 and w[1] in ("unit", "move"):
        x, y = shifts.setdefault(w[2], (chance.randint(-350, 350), chance.randint(-350, 350)))
        at = 4 if w[1] == "unit" else 3
        w[at], w[at + 1] = str(int(w[at]) + x), str(int(w[at + 1]) + y)
    out.append(" ".join(w))
open(sys.argv[2], "w", newline="\n").write("\n".join(out))
