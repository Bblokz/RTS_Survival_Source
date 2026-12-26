"""One import for one short gap:  DEV=1 sh run_headless.sh .../import_all.py import_all
Flames that end with their house, sparks and smoke recipe, birds in the air. Waits (at most 8 minutes) until no program holds any of the files, before it loads anything, then does all three."""
import glob, runpy, sys
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity"]
import lct_common as k      # noqa: E402
ATMO = k.ROOT + "Content" + k.HOME[5:] + "/Atmosphere/"; game = lambda f: f.replace("\\", "/").replace(k.ROOT + "Content/", "/Game/")[:-7]      # noqa: E731
FILES = [game(f) for f in glob.glob(ATMO + "Threads/*.uasset") + glob.glob(ATMO + "BP_*.uasset") + glob.glob(ATMO + "NET_*.uasset") + [ATMO + "NS_WAR_ATM_Flames.uasset"]]
FILES += [f for n in ("FlockPigeon", "FlockSwift", "FlockGull", "RoostPigeonAir", "RoostGullAir") for f in (k.MATERIALS + "/MI_WAR_LCT_" + n, k.MESHES + "/SM_WAR_LCT_" + n)] + [k.MATERIALS + "/M_WAR_LCT_Bird"] + [k.HOME + "/BP_WAR_LCT_Flock" + n for n in ("Pigeons", "Swifts", "Gulls")]
k.held(FILES)
for script, *args in (("flame_end.py",), ("build.py", "steps=air"), ("atmo_build.py", "only=threads,reach,warm")):
    sys.argv = [script, *args]; k.log("====", script)
    try: runpy.run_path(k.TOOL + "/" + script)
    except SystemExit: pass
    except Exception as e: k.error(script, repr(e))      # noqa: BLE001
k.log("ALL THREE", "errors:", len(k.ERRORS))
