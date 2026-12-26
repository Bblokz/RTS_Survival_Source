"""Makes the test map: atmo_place.run() on a private copy of Coop_Paris (/Game/RTS_Survival/Maps/COOP/TMP_ParisAtmo, git-ignored), saves only that copy.
NEVER save Coop_Paris from a commandlet like this one: loading starts a full navmesh rebuild that never runs without editor ticks, so the saved map has no
navmesh (31.7 MB became 16.8 MB).  Fine for pictures, wrong for the game.
ATMO_AREA=x0,x1,y0,y1 places a part only.  Started by run_look.sh."""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(sys.argv[0])) if os.path.isfile(sys.argv[0]) else "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/atmosphere")
import atmo_place      # noqa: E402

COPY = "/Game/RTS_Survival/Maps/COOP/TMP_ParisAtmo"
world = unreal.EditorLoadingAndSavingUtils.load_map(COPY)
assert world.get_path_name().startswith(COPY)
area = os.environ.get("ATMO_AREA")
r = atmo_place.run([float(v) for v in area.split(",")] if area else None)
for f in r["fires"]:
    unreal.log_warning("PARATMO fire %s %s on %s" % (f["key"], f["size"], f["host"]))
unreal.log_warning("PARATMO copy saved %s" % unreal.EditorLoadingAndSavingUtils.save_map(world, COPY))
if os.environ.get("ATMO_PAIR"):          # the same map without the ground fog (..NF), and without anything of mine (..0), for the cost and for pictures side by side
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for tail, prefix in (("NF", atmo_place.PREFIX + "Fog_"), ("0", atmo_place.PREFIX)):
        sub.destroy_actors([a for a in sub.get_all_level_actors() if a.get_actor_label().startswith(prefix)])
        unreal.log_warning("PARATMO pair saved %s %s" % (unreal.EditorLoadingAndSavingUtils.save_map(world, COPY + tail), tail))
