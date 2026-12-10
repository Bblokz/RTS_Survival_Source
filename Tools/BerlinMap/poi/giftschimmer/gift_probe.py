# Probe for the Giftschimmer foliage pass on Ger_Berlin: every Radixite resource actor (class or label), the crater
# crystal, existing FOL_Gift_ actors. Prints JSON lines.
import json
import unreal

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
print("map", world.get_path_name())
rows = []
for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
    cls = a.get_class().get_name()
    lab = a.get_actor_label()
    if "Radixite" in cls or "radixite" in lab.lower() or lab.startswith(("RES_", "GZC_", "FCRATER_", "FOL_Gift")):
        p = a.get_actor_location()
        rows.append(dict(label=lab, cls=cls, x=round(p.x), y=round(p.y), z=round(p.z),
                         folder=str(a.get_folder_path())))
json.dump(rows, open("D:/UE5Projects/RTS_Survival/Saved/GroundFoliage/giftschimmer/berlin_probe.json", "w"), indent=1)
from collections import Counter
print(len(rows), Counter(r["cls"] for r in rows).most_common(20))
