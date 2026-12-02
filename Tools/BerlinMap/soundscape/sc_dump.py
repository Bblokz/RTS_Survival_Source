"""Read-only dump of Ger_Berlin for the soundscape spot picker (run through sc_cmd.py; nothing saved).

Writes Saved/BerlinSoundscape/dump.json: label, class, folder, x, y, z, yaw and the actor's bounds (origin + extent of
its primitive components) for every actor except decals, lights and volumes.
"""
import collections
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinSoundscape/dump.json'
SKIP = ('DecalActor', 'WorldDataLayers', 'WorldPartitionMiniMap', 'Brush', 'PointLight', 'SpotLight', 'RectLight')

sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rows = []
counts = collections.Counter()
for a in sub.get_all_level_actors():
    cls = a.get_class().get_name()
    if cls in SKIP or cls.endswith('Volume'):
        continue
    loc = a.get_actor_location()
    try:
        origin, extent = a.get_actor_bounds(False)
        box = [round(origin.x), round(origin.y), round(origin.z), round(extent.x), round(extent.y), round(extent.z)]
    except Exception:  # noqa: BLE001
        box = None
    rows.append({'label': a.get_actor_label(), 'class': cls, 'folder': str(a.get_folder_path()),
                 'x': round(loc.x), 'y': round(loc.y), 'z': round(loc.z), 'yaw': round(a.get_actor_rotation().yaw, 1),
                 'box': box})
    counts[cls] += 1
json.dump({'actors': rows}, open(OUT, 'w'), indent=0)
print('wrote %d actors' % len(rows))
for cls, n in counts.most_common(80):
    print(n, cls)
