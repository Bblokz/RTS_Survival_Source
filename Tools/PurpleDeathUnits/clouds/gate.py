"""python gate.py SECONDS command...   As organisms/limited.py, but when the turn on the graphics card comes before Saved/.../clouds/look/ready exists, it gives the card back at once."""
import os
import sys
if "-nullrhi" not in sys.argv and not os.path.exists("D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/clouds/look/ready"):
    print("gate: not ready yet, the card goes back")
    sys.exit(3)
sys.argv[0] = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/organisms/limited.py"
exec(open(sys.argv[0], encoding="utf-8").read())
