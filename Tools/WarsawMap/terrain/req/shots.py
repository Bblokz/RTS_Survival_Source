# What the queued picture job takes: full_set.py, or the request file named in terrain/shots.txt.
import os
_f = pc.WORK + "shots.txt"
_what = open(_f).read().strip() if os.path.exists(_f) else "full_set.py"
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/" + _what).read(), globals())
