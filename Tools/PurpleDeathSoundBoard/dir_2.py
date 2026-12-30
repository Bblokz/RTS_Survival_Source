from kit import *
from dir_2_spines import S as _spines
D = dict(_spines)
try:
    from dir_2_rest import S as _rest; D.update(_rest)
except ModuleNotFoundError: pass
if __name__ == "__main__": render("dir_2", sys.argv[1:])
