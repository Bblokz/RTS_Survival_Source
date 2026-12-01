import unreal
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
sp = [a for a in EAS.get_all_level_actors() if a.get_actor_label() == "RY_Strongpoint"][0]
names = [n for n in dir(sp) if not n.startswith("_")]
base = set(dir(unreal.Actor))
for n in names:
    if n in base: continue
    try:
        v = sp.get_editor_property(n)
        print(n, "=", str(v)[:160])
    except Exception:
        pass
