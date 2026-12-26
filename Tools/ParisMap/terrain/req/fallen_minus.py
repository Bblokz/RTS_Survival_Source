# After load.py (and try_gap.py): the Seine package's test "stairs_fallen_minus", results in <tag>/fallen/drives.txt instead of the Seine folder
import importlib, os, sys
if "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/seine" not in sys.path: sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/seine")
import paris_play, stairs_play
importlib.reload(paris_play); importlib.reload(stairs_play)
paris_play.DRIVES = stairs_play.trips(os.environ.get("PARIS_TURNS", "fallen minus")); paris_play._drive = stairs_play._judge
pc.clear_prefix("TEST_")
os.makedirs(pc.WORK + os.environ.get("PARIS_TAG", "r4") + "/fallen", exist_ok=True)
_defer = paris_play.start("drive", os.environ.get("PARIS_TAG", "r4") + "/fallen")
