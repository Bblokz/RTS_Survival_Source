"""Read-only: are all host links of the soundscape in the saved Berlin maps? Loads both maps, saves nothing.

    sh Source/Tools/BerlinMap/soundscape/run_headless.sh D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/soundscape/sc_check_links.py links
Prints SND_LINKS lines and a PASS or FAIL for each map. Read those, not the exit code: it is 1 because of unrelated reports while loading."""
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/soundscape")
import sc_links


def check(package):
    world = unreal.EditorLoadingAndSavingUtils.load_map(package)
    if world is None or world.get_path_name().split(".")[0] != package:
        return ["the map did not open"]
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
    hosts, spots = sc_links.pairs(actors)
    unreal.log("SND_LINKS %s: %d actors, %d hosts, %d linked spot actors" % (package, len(actors), len(hosts), sum(map(len, spots.values()))))
    return sc_links.problems(actors)


for name in sc_links.MAPS:
    wrong = check(name)
    for line in wrong:
        unreal.log("SND_LINKS %s: %s" % (name, line))
    unreal.log("SND_LINKS %s %s" % ("FAIL" if wrong else "PASS", name))
