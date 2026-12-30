from kit import *
from dir_4_core import D
import importlib
for part in ("dir_4_move", "dir_4_move2", "dir_4_clouds", "dir_4_voice", "dir_4_attack", "dir_4_ground"):
    if os.path.exists(os.path.dirname(os.path.abspath(__file__)) + "/%s.py" % part): importlib.import_module(part)
if __name__ == "__main__": render("dir_4", sys.argv[1:])
