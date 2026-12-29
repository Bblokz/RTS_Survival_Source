"""court_list.py: the closed courts of Coop_Paris (PNAV_Pocket: ground that no unit can reach while every wall stands). Read only, never
saves. Writes Saved/Paris/ruins2/fall/courts.json; ruin_fall_build.py STEPS=courts puts the places into DA_ParisRuinCatalog."""
import json
import unreal

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level('/Game/RTS_Survival/Maps/COOP/Coop_Paris')
rows = []
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if not a.get_actor_label().startswith('PNAV_Pocket'):
        continue
    for b in a.get_components_by_class(unreal.BoxComponent):
        t, e = b.get_world_transform(), b.get_scaled_box_extent()
        rows.append([round(v, 1) for v in t.translation.to_tuple() + e.to_tuple()] + [round(t.rotation.rotator().yaw, 1), bool(b.get_editor_property('dynamic_obstacle'))])
json.dump(rows, open('D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/fall/courts.json', 'w'))
unreal.log('RUINFALL COURTS %d boxes, turned %d, not an obstacle %d' % (len(rows), sum(1 for r in rows if abs(r[6]) > 0.1), sum(1 for r in rows if not r[7])))
