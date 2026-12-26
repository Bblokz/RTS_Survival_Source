"""One run makes or refreshes every asset of the mission. Started by build.sh in a commandlet."""
import runpy
import sys
import traceback

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content")

import ue                       # noqa: E402
import import_layout            # noqa: E402
import build_data               # noqa: E402
import build_stages             # noqa: E402

for step in (import_layout, build_data, build_stages):
    try:
        step.run()
    except Exception:
        ue.problem("%s stopped: %s" % (step.__name__, traceback.format_exc()))
if ue.finish("assets"):
    # In the same editor: a second place in the queue costs far more than the map.
    runpy.run_path(ue.__file__.replace("ue.py", "make_flat_map.py"))
