"""Agent 3: Nest building, Worm Well, egg, unit attacks, deaths, merging. The blocks are in dir_3_base.py."""
from kit import *
import dir_3_buildings, dir_3_attacks, dir_3_ends
D = {**dir_3_buildings.D, **dir_3_attacks.D, **dir_3_ends.D}
if __name__ == "__main__": render("dir_3", sys.argv[1:])
