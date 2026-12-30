from kit import *
import importlib
D = {}
for _p in ("hit", "beat", "death", "calls", "ruin", "vehicle", "planned"):
    if os.path.exists(os.path.join(os.path.dirname(os.path.abspath(__file__)), "dir_1_%s.py" % _p)): D.update(importlib.import_module("dir_1_" + _p).D)
if __name__ == "__main__": render("dir_1", sys.argv[1:])
