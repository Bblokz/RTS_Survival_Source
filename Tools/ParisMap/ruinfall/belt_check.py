"""belt_check.py: can a player hit the ruins outside the play area? Read only."""
import unreal
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level('/Game/RTS_Survival/Maps/COOP/Coop_Paris')
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    n = a.get_actor_label()
    if n.startswith(('BELT_', 'END_')):
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            o, e = a.get_actor_bounds(False)
            unreal.log('RUINFALL BELT %s %s collision=%s count=%s x %.0f..%.0f y %.0f..%.0f' % (n, c.get_class().get_name(), str(c.get_collision_enabled()).split('.')[-1].split(':')[0],
                       c.get_instance_count() if isinstance(c, unreal.InstancedStaticMeshComponent) else 1, o.x - e.x, o.x + e.x, o.y - e.y, o.y + e.y))
