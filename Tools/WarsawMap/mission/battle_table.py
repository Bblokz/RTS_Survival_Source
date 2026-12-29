"""battle_table.py <tag>...   One line per judged battle, all times in seconds from the first attack order (logs/game_<tag>.txt)."""
import os
import re
import sys
LOGS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../../Saved/Warsaw/mission/logs/")


def seconds(line):
    m = re.match(r"\[[\d.]+-(\d+)\.(\d+)\.(\d+)", line)
    return int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) if m else None


def read(tag):
    start, row, killed = None, {"gate": "-", "breach": "-", "end": "open", "losses": 0, "seed": "-", "ammo": "-"}, {}
    for line in open(LOGS + "game_%s.txt" % tag, encoding="utf-8", errors="ignore"):
        now, text = seconds(line), line.split("RTS_WARSAW ")[-1]
        if now is None: continue
        if start is None and "script [Fight" in text: start = now
        # The battery also falls silent at the end of the mission; that says nothing about the dump.
        if text.startswith("battery ammo=") and row["end"] == "open": row["ammo"] = text.split()[1][5:]
        if start is None: continue
        if "garrison_dead point=g_gate" == text.strip(): row["gate"] = now - start
        m = re.match(r"event EWarsawEventType::(Breached|Won|Lost) .*? v=([\d.]+)", text)
        if m and m[1] == "Breached": row["breach"] = now - start
        elif m: row["end"] = "%s %d" % (m[1].lower(), now - start)
        if text.startswith("battle lost="): row["losses"] += 1
        m = re.match(r"battle killed=(\S+) of=1 by=(\S+)", text)
        name = re.sub(r"_C_\d+$", "", m[2]) if m else ""
        if m: killed[name] = killed.get(name, 0) + 1
        m = re.match(r"result won=(\d) seed=([\d.]+) blueprints=(\d+)", text)
        if m: row["seed"] = "%s, %s blueprints" % (m[2], m[3])
    return row, killed


for tag in sys.argv[1:]:
    row, killed = read(tag)
    print("%s | gate %s | breach %s | end %s | losses %d | seed %s | 152 mm kills %d (battery ammo %s)" % (
        tag, *(row[k] for k in ("gate", "breach", "end", "losses", "seed")), sum(n for k, n in killed.items() if "152mm" in k or "ML20" in k), row["ammo"]))
    print("   killed by: " + ", ".join("%s %d" % (k, n) for k, n in sorted(killed.items(), key=lambda i: -i[1])))
