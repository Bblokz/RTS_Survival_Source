"""Compares the swapped Ger_Berlin wrecks/cars with Saved/BerlinImprovements/before_snapshot.json (taken before the
swap): same label, folder, transform and car paint, new scavengeable class; no old decorative class left."""
import json
snap = json.load(open('D:/UE5Projects/RTS_Survival/Saved/BerlinImprovements/before_snapshot.json'))
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
by_label = {a.get_actor_label(): a for a in EAS.get_all_level_actors()}
problems, checked = [], 0
for rec in snap['wrecks'] + snap['cars']:
    a = by_label.get(rec['label'])
    if a is None:
        problems.append('missing ' + rec['label']); continue
    checked += 1
    if not isinstance(a, unreal.ScavengeableObject):
        problems.append('not scavengeable %s %s' % (rec['label'], a.get_class().get_name()))
    l, r, s = a.get_actor_location(), a.get_actor_rotation(), a.get_actor_scale3d()
    if max(abs(l.x-rec['loc'][0]), abs(l.y-rec['loc'][1]), abs(l.z-rec['loc'][2])) > 1 or \
       max(abs(((r.yaw-rec['rot'][2]+180) % 360)-180), abs(r.pitch-rec['rot'][1]), abs(r.roll-rec['rot'][0])) > 0.1 or \
       max(abs(s.x-rec['scale'][0]), abs(s.y-rec['scale'][1]), abs(s.z-rec['scale'][2])) > 1e-3:
        problems.append('transform %s' % rec['label'])
    if str(a.get_folder_path()) != rec['folder']:
        problems.append('folder %s %s' % (rec['label'], a.get_folder_path()))
    if 'Paint' in rec:
        p = a.get_editor_property('Paint')
        if max(abs(p.r-rec['Paint'][0]), abs(p.g-rec['Paint'][1]), abs(p.b-rec['Paint'][2])) > 1e-4 or \
           a.get_editor_property('RandomPaint') != rec['RandomPaint']:
            problems.append('paint %s' % rec['label'])
OLD = ('BP_Env_Destroyed', 'BP_Civilian_Dest_Bus', 'BP_Cover_OldCar')
left = [a.get_actor_label() for a in EAS.get_all_level_actors() if a.get_class().get_name().startswith(OLD)]
print('checked', checked, 'problems', len(problems), problems[:20])
print('old decorative classes left', left)
print('scavengeable total', sum(1 for a in EAS.get_all_level_actors() if isinstance(a, unreal.ScavengeableObject)))
