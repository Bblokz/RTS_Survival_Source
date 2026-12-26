"""Flames end with their house:  DEV=1 sh run_headless.sh .../flame_end.py flame_end ["trial" | "check"]
Sets "Inactive Response" of the live emitters in NS_WAR_ATM_Flames to Kill: when the system is switched off (RTSHostBoundSpotSubsystem, EndSpot) its living flames go at once and do not burn on in the air.
While it burns nothing changes: same rate, same life, same cost. First on a copy that is deleted again; the real system only if that went well (trial: the copy only).
Run it again after atmo_build.py's step 'systems', which makes the system anew. The sparks of the columns have the same setting in atmo_build.py, sparks()."""
import json, sys
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity"]
import unreal
from lct_common import *      # noqa: E402,F401,F403
REAL, COPY = HOME + "/Atmosphere/NS_WAR_ATM_Flames", HOME + "/Atmosphere/TMP_FlamesTrial"; KILL = "Kill (Emitter and Particles Die Immediately)"


def switches(path, emitter): return next(m for m in d("niagara", "get_emitter_modules", system_path=path, emitter_name=emitter)["modules"] if m["module"] == "EmitterState").get("static_switches")


def end_at_once(path):
    live = [e["name"] for e in d("niagara", "get_niagara_summary", system_path=path)["emitters"] if e["enabled"]]
    for e in live:
        log("before", e, json.dumps(switches(path, e)))
        d("niagara", "set_niagara_module_parameter", system_path=path, emitter_name=e, module_name="EmitterState", parameter_name="Inactive Response", string_value=KILL, script_section="emitter_update")
        now = json.dumps(next((s for s in switches(path, e) if s.get("name") == "Inactive Response"), None)); log("after", e, now)
        if "Kill" not in now and "NewEnumerator1" not in now: error("not set", e, now)
    r = d("niagara", "niagara_get_system_compile_state", system_path=path); log("compile", r.get("aggregate_status"), "errors", r.get("error_count"), "warnings", r.get("warning_count"))
    if r.get("aggregate_status") != "ok" or r.get("error_count"): error("compile", json.dumps(r)[:900])


def check():
    """Reads only: loads the saved systems in this fresh program and says what they do at the end."""
    for e in ("Fire", "Blow_ember"): now = json.dumps(next(s for s in switches(REAL, e) if s.get("name") == "Inactive Response")["current_value_display"]); log("saved", e, now); error("not Kill", e) if "Kill (" not in now else None
    paths = [REAL] + [HOME + "/Atmosphere/Threads/NS_WAR_ATM_" + n for n in ("Column_Big", "Column_Mid", "Column_Thin", "Smoulder_Wisp", "Smoulder_Shell", "Smoulder_Heavy", "Smoulder_Dark", "Chimney_Grey", "Chimney_Black")]
    for p in paths:
        r = d("niagara", "niagara_get_system_compile_state", system_path=p); ok = unreal.load_asset(p) is not None and r.get("aggregate_status") == "ok" and not r.get("error_count"); log("loads", p.split("/")[-1], ok, r.get("aggregate_status")); error("does not load", p, json.dumps(r)[:400]) if not ok else None


if "check" in sys.argv: check()
else:
    if "trial" not in sys.argv: held([REAL])
    if ASSETS.does_asset_exist(COPY): ASSETS.delete_asset(COPY)
    ASSETS.duplicate_asset(REAL, COPY)
    try: end_at_once(COPY)
    finally: ASSETS.delete_asset(COPY)
if not {"trial", "check"} & set(sys.argv) and not ERRORS:
    end_at_once(REAL); save(REAL) if not ERRORS else None
log("DONE flame_end", sys.argv[1:], "errors:", len(ERRORS))
