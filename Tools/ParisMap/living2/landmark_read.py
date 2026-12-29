"""landmark_read.py <match folder>: what did host and guest see of the landmarks, before the guest left and after it came back?"""
import re, sys
NEED = ("BP_Paris_ArcDeTriomphe", "BP_Paris_InvalidesDome", "BP_ParisLmk_Chaillot"); last, first, left, seen, bad = {}, {}, 0, 0, []
for side in ("host", "guest"):
    for line in open("%s/%s.log" % (sys.argv[1], side), encoding="utf-8", errors="replace"):
        m = re.match(r"^\[[\d.]+-(\d+)\.(\d+)\.(\d+)", line); clock = ":".join(m.groups()) if m else ""
        if side == "guest" and "RTS_RUINFALL LEAVES" in line: left += 1; seen = 0; print(clock, "guest LEAVES"); last["before"] = dict(last.get("guest", {})); last["guest"] = {}
        m = re.search(r"ARCTEST (host|guest) (.*)", line)
        if not m: continue
        if m[2].startswith("SEES"):
            _s, t, n, rest = m[2].split(" ", 3); last.setdefault(side, {})[n] = rest; first.setdefault(side, {}).setdefault(n, rest)
        else: print(clock, side, m[2][:300]); bad += ["script fault"] * m[2].startswith("FAULT")
for n in sorted(set(first.get("host", {})) | set(first.get("guest", {}))):
    print("%-26s host start: %s | host end: %s | guest before: %s | guest back: %s" % (n, first["host"].get(n), last["host"].get(n), last.get("before", {}).get(n), last.get("guest", {}).get(n)))
    for who in ("host", "guest"):
        x = last.get(who, {}).get(n) or "nothing"
        if "hidden=0" not in x or "solid=0/" in x or "solid" not in x: bad.append("%s: %s sees %s" % (n, who, x))
        elif n in NEED and "holes=0" in x: bad.append("%s: no holes on the %s" % (n, who))
print("guest left and came back:", left, "| LANDMARK MATCH", "GOOD" if left and not bad else "FAULTS %s" % bad)
