# Orsay barrels: one harvester with a real order, alone or while a Tiger drives out of the hall.  _MODE and _WAIT come from the small files orsay_*.py
import os, paris_play; importlib.reload(paris_play)
_keep = {k: v for k, v in paris_play.DRIVES.items() if k == "harvester orsay 3" or (_MODE != "alone" and k == "tiger orsay")}
paris_play.DRIVES.clear(); paris_play.DRIVES.update(_keep)
paris_play.DELAY.clear(); paris_play.DELAY["harvester orsay 3"] = _WAIT
print("ORSAY", _MODE, "harvester starts after", _WAIT, "s")
_defer = paris_play.start("drive", os.environ.get("PARIS_TAG", "r3"))
