"""Reads Coop_Paris fresh and saves nothing: how many actors, and do all of mine stand where atmo_spots.json wants them?   bash run_cmdlet.sh <this file> count [expected number]"""
import json
import math
import sys

import unreal

say = lambda *a: unreal.log_warning("PARATMO COUNT " + " ".join(str(x) for x in a))      # noqa: E731
unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/COOP/Coop_Paris")
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
mine = [a for a in actors if a.get_actor_label().startswith("PAR_ATMO_")]
spots, wrong = json.load(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/atmosphere/atmo_spots.json")), []
at = {a.get_actor_label(): a.get_actor_location() for a in mine}
for s in spots["smoke"]:
    p = at.get("PAR_ATMO_" + s["name"])
    if p is None or math.dist((p.x, p.y, p.z), s["at"]) > 1.0:
        wrong.append(s["name"])
fires = [k for k in at if k.startswith("PAR_ATMO_Fire_")]
flames = [(p.x, p.y, p.z) for k, p in at.items() if "Smoke_" not in k and "Fog" not in k]
for f in spots["fires"]:
    if min(math.dist(f["flames"][0][:3], p) for p in flames) > 1.0:
        wrong.append(f["key"])
kinds = {}
for a in actors:
    k = a.get_actor_label().split("_")[0]
    kinds[k] = kinds.get(k, 0) + 1
say("actors", len(actors), "mine", len(mine), "smokes", len(spots["smoke"]), "fires", len(fires), "not in place", wrong or "none", "|", sorted(kinds.items(), key=lambda q: -q[1])[:14])
say("DONE")
