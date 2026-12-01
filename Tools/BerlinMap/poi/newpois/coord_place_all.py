"""Coordinator pass (2026-12-01): run the four new-POI place() calls on the loaded Ger_Berlin, one after another.
Sent through npoi_cmd.py to the coordinator's -nullrhi editor. Saves nothing; npoi_save.py does the guarded save.
Set NPOI_ONLY = ["church", ...] in the namespace first to run a subset."""
import importlib
import json
import os
import sys
import traceback

MAP = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap"
POI_ROOT = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/coord/"
os.makedirs(OUT, exist_ok=True)

if "NPOI_EXPECT_MTIME" not in globals():
    NPOI_EXPECT_MTIME = os.path.getmtime(MAP)
    print("recorded map mtime at load", NPOI_EXPECT_MTIME)

ORDER = globals().get("NPOI_ONLY") or ["gasometer", "church", "harbour", "boulevard"]
results = {}
for poi in ORDER:
    path = POI_ROOT + poi
    if path not in sys.path:
        sys.path.insert(0, path)
    try:
        mod = importlib.import_module(poi + "_place")
        importlib.reload(mod)
        rep = mod.place()
        results[poi] = {"ok": True, "report": rep}
        print("PLACE OK", poi)
    except Exception:
        results[poi] = {"ok": False, "error": traceback.format_exc()}
        print("PLACE FAIL", poi)
        print(results[poi]["error"])
json.dump(results, open(OUT + "place_all.json", "w"), indent=1, default=str)
print("summary", {k: v["ok"] for k, v in results.items()})
