# After load.py and try_gap.py: squads that walk past the closed metro corner on the quay, down the stair beside it and out of the station
import importlib, os, paris_play; importlib.reload(paris_play)
_top, _bed = (-3400.0, 14000.0), (-900.0, 13900.0)
paris_play.DRIVES = {"squad quay edge": ("squad", 1, (-2960.0, 13300.0), [("along the edge", (-2960.0, 13900.0)), ("back", (-2960.0, 13100.0)), ("down the stair", _bed), ("up again", _top)]),
                     "squad bed station": ("squad", 1, (-1500.0, 13050.0), [("up the stair", _top), ("back to the station", (-1500.0, 13050.0)), ("up again", _top)])}
paris_play.DELAY = {}
_defer = paris_play.start("drive", os.environ.get("PARIS_TAG", "r4") + "/fallen")
