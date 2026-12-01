"""Coordinator pass (2026-12-01): run the four new-POI check() calls after the single nav rebuild. Read-only.
Writes Saved/BerlinPOI/coord/check_<poi>.txt and prints the PASS/FAIL count per POI."""
import contextlib
import importlib
import inspect
import io
import os
import sys
import traceback

POI_ROOT = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/coord/"
os.makedirs(OUT, exist_ok=True)

ORDER = globals().get("NPOI_ONLY") or ["gasometer", "church", "harbour", "boulevard"]
for poi in ORDER:
    path = POI_ROOT + poi
    if path not in sys.path:
        sys.path.insert(0, path)
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf):
            mod = importlib.import_module(poi + "_check")
            importlib.reload(mod)
            if "lanes" in inspect.signature(mod.check).parameters:
                mod.check(lanes=True)
            else:
                mod.check()
    except Exception:
        buf.write("CHECK CRASHED\n" + traceback.format_exc())
    text = buf.getvalue()
    open(OUT + "check_%s.txt" % poi, "w", encoding="utf-8").write(text)
    lines = text.splitlines()
    n_pass = sum(1 for l in lines if l.lstrip().startswith("PASS"))
    n_fail = sum(1 for l in lines if l.lstrip().startswith("FAIL"))
    print("CHECK %-10s PASS %3d  FAIL %3d%s" % (poi, n_pass, n_fail, "  CRASHED" if "CHECK CRASHED" in text else ""))
    for l in lines:
        if l.lstrip().startswith("FAIL"):
            print("   ", l[:220])
