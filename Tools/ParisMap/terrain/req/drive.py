# After load.py: play test without graphics (paris_play.py), writes <tag>/drives.txt
import os
import paris_play; importlib.reload(paris_play)
_defer = paris_play.start("drive", os.environ.get("PARIS_TAG", "r3"))
