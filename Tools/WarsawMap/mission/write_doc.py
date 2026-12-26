"""Writes the checkpoint table of Source/Docs/Campaign/WarsawTesting.md from content/checkpoints.json. Run it after a change there."""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)) + "/content")
import plan  # noqa: E402

DOC = plan.ROOT + "/Source/Docs/Campaign/WarsawTesting.md"
NAMES = {"Brewery": "brewery", "Power": "power station", "OldTown": "Old Town"}
BEGIN, END = "<!-- begin checkpoints -->", "<!-- end checkpoints -->"


def pocket(name, row):
    text = "%s %s" % (NAMES[name], {"Hungry": "%.0f%%" % (row["Food"] * 100), "Joined": "joined, %.0f%%" % (row["Food"] * 100), "Fallen": "fallen"}[row["Life"]])
    return text + (", road blocked" if row["bIsBlocked"] else "")


def line(row):
    state = "; ".join(pocket(name, data) for name, data in row["pockets"].items())
    if row["breached"]:
        state += "; vault %d of %d s" % (row["vault"] - row["burned"], row["vault"])
    return "| `%s` | %d:%02d | %s | %s |" % (row["name"], row["clock"] // 60, row["clock"] % 60, state, row["look_at"])


rows = ["| Checkpoint | Clock | State | What to look at |", "|---|---|---|---|"] + [line(row) for row in plan.checkpoints()]
table = "\n".join([BEGIN, *rows, END])
text = open(DOC, encoding="utf-8").read()
if "CHECKPOINTS_HERE" in text:
    text = text.replace("CHECKPOINTS_HERE", table)
else:
    text = re.sub(re.escape(BEGIN) + ".*?" + re.escape(END), lambda _: table, text, flags=re.S)
open(DOC, "w", encoding="utf-8", newline="\n").write(text)
print(table)
