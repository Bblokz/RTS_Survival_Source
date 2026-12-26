# Terrain's nav boxes with the current seine_line.py, then one rebuild; waits until it is quiet for 15 s.
import time
import paris_map_build as mb
mb.step_nav_areas()
pc.rebuild_navigation()
_t = {"t0": time.time(), "ok": None}
def _wait():
    now = time.time()
    if pc.nav_busy():
        _t["ok"] = None
    elif _t["ok"] is None:
        _t["ok"] = now
    if _t["ok"] and now - _t["ok"] > 15 and now - _t["t0"] > 25:
        print("nav ready after %.0f s" % (now - _t["t0"]))
        return True
    if now - _t["t0"] > 1500:
        raise RuntimeError("nav never finished")
    return False
_defer = _wait
