"""The film of ../play/duel_film.py with the four worms: each fights a German squad and then a Panzer IV. Same arguments."""
import re

PLAY = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/play/duel_film.py"
WORMS = '''CREATURES = [("burrower", PD + "Burrower/BP_PD_Burrower.BP_PD_Burrower_C", 2200, 22, 2500),
             ("lasher", PD + "Lasher/BP_PD_Lasher.BP_PD_Lasher_C", 2200, 24, 2500),
             ("rootrunner", PD + "RootRunner/BP_PD_RootRunner.BP_PD_RootRunner_C", 2200, 18, 2400),
             ("reclaimer", PD + "Reclaimer/BP_PD_Reclaimer.BP_PD_Reclaimer_C", 1400, 18, 2300)]
'''
source, count = re.subn(r"CREATURES = \[.*?\)\]\n", lambda _: WORMS, open(PLAY, encoding="utf-8").read(), flags=re.S)
assert count == 1, "the list of creatures in " + PLAY + " has changed"
exec(compile(source, PLAY, "exec"))
