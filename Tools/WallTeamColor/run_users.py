import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "InfantryVetCamo"))
import infcamo
WORK = infcamo.PROJECT + "/Saved/WallTeamColor"
infcamo.HERE = HERE
infcamo.run_python("ue_wall_users.py", ["--out=" + WORK + "/users.json"], WORK + "/users.log")
print(open(WORK + "/users.json").read())
