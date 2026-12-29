"""first_game.sh, step 1: puts the trial actors (Decoy_Work) into my own copy of Ger_Velbert and saves that copy, nothing else."""
import json
import unreal
MAP = '/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Decoy_Proof'
log = lambda m: unreal.log_warning('DECOY ' + m)  # noqa: E731
les, sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem), unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(MAP)
w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if w.get_path_name().split('.')[0] != MAP:
    raise SystemError('wrong map ' + w.get_path_name())
plan = json.load(open('V:/RR_Velbert/decoy/placement.json'))['actors']
names, tags = {p['class'].rsplit('.', 1)[1] for p in plan}, {p['tags'][0] for p in plan}
old = [a for a in sub.get_all_level_actors() if a.get_class().get_name() in names or tags & {str(t) for t in a.get_editor_property('tags')}]
where = {str(a.get_editor_property('tags')[0]): (a.get_actor_location(), a.get_actor_rotation()) for a in old if a.get_editor_property('tags')}
for a in old:
    sub.destroy_actor(a)
for p in plan:
    at, rot = where.get(p['tags'][0], (unreal.Vector(*p['at']), unreal.Rotator(0, 0, 0)))
    a = sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(p['class'].split('.')[0].replace('/Decoy/', '/Decoy_Work/')), at, rot)
    a.set_editor_property('tags', p['tags'])
log('proof map: %d live actors out, %d trial actors in, saved %s' % (len(old), len(plan), les.save_current_level()))
