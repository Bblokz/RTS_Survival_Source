"""test.sh states   Dry run of pics.py without a graphics card on my copy of the map: every state switch and every step before a picture is called once, no picture is taken. Saves nothing."""
import os
import sys
import traceback

import unreal as u

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/" + d for d in ("terrain", "living")]
import vel_common as pc             # noqa: E402

try:
    pc.without_graphics()
    os.environ["SHOTS"] = "map_lie1+map_lie3+map_works+map_warm+map_stumps"
    keep, u.register_slate_post_tick_callback = u.register_slate_post_tick_callback, lambda f: None
    import pics                     # noqa: E402
    u.register_slate_post_tick_callback = keep
    pics.OUT = "V:/RR_Velbert/living/test/"      # the lists of what burns land there as well
    jobs = pics.map_jobs()
    for n, job in enumerate(jobs):
        job[4]()
        if job[0].endswith(("_start.png", "_dark.png", "_fallen.png", "_lie1_1.png")):
            mine = [a for a in pc.all_actors() if a.get_actor_label().startswith("VEL_LIV_") and not a.is_temporarily_hidden_in_editor()]
            lamps = sum(c.is_visible() for a in mine for c in a.get_components_by_class(u.LightComponent))
            smokes = sum(c.is_visible() and c.get_editor_property("auto_activate") for a in mine for c in a.get_components_by_class(u.NiagaraComponent))
            u.log("VELLIV DRY %s: mine shown %d, lamps on %d, effects on %d" % (os.path.basename(job[0]), len(mine), lamps, smokes))
    u.log("VELLIV DRY done, %d steps without a fault" % len(jobs))
except Exception:  # noqa: BLE001
    u.log("VELLIV DRY ERROR " + traceback.format_exc())
u.SystemLibrary.quit_editor()
