"""Writes the checkpoint table of Source/Docs/Campaign/VelbertTesting.md from content/checkpoints.json. Run it after a change there."""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)) + "/content")
import plan  # noqa: E402

DOC = plan.ROOT + "/Source/Docs/Campaign/VelbertTesting.md"
BEGIN, END = "<!-- begin checkpoints -->", "<!-- end checkpoints -->"


def line(row):
    state = [row["stage"]]
    if row["lit"]:
        state.append("lie lit, %d of 4 halls stand, conviction %d%%" % (row["dummies"].count("Standing"), row["conviction"]))
    if row["clues"]:
        state.append("%d clues" % row["clues"])
    if row["stage"] == "HoldWorkshop":
        state.append("%d s to hold, %d mills left" % (row["hold_left"], 3 - len(row["lost_mills"])))
        if row["lies_fallen"] < 3:
            state.append("fallen lies: %d" % row["lies_fallen"])
        if row["guns_destroyed"]:
            state.append("howitzers dead")
    return "| `%s` | %d:%02d | %s | %s |" % (row["name"], row["clock"] // 60, row["clock"] % 60, "; ".join(state), row["look_at"])


rows = ["| Checkpoint | Clock | State | What to look at |", "|---|---|---|---|"] + [line(row) for row in plan.checkpoints()]
table = "\n".join([BEGIN, *rows, END])
text = open(DOC, encoding="utf-8").read()
if "CHECKPOINTS_HERE" in text:
    text = text.replace("CHECKPOINTS_HERE", table)
else:
    text = re.sub(re.escape(BEGIN) + ".*?" + re.escape(END), lambda _: table, text, flags=re.S)
open(DOC, "w", encoding="utf-8", newline="\n").write(text)
print(table)
