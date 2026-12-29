"""One run makes or refreshes every asset of the mission. Started by build.sh in a commandlet; the flat map follows in a fresh one."""
import sys
import traceback

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content")

import ue                       # noqa: E402
import import_layout            # noqa: E402
import build_data               # noqa: E402
import build_stages             # noqa: E402

for step in (import_layout, build_data, build_stages):
    try:
        step.run()
    except Exception:
        ue.problem("%s stopped: %s" % (step.__name__, traceback.format_exc()))
ue.finish("assets")
