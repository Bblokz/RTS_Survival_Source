# After a build or load.py: real harvesting at every metal pile of the players' own fields
import os
os.environ["PARIS_DRIVES"] = "field"
import paris_play; importlib.reload(paris_play)
os.environ.pop("PARIS_DRIVES")
_defer = paris_play.start("drive", os.environ["PARIS_TAG"])
