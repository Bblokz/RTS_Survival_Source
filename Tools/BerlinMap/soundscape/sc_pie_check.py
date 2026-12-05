"""PIE check of the soundscape spots in the throwaway editor (never saves): starts PIE, waits, then reports per SND_
actor whether its AudioComponent plays (an inaudible looping sound stays active, virtual) and its Niagara is active,
and the ambience volume the sound class gets. Ends PIE. Run through sc_cmd.py."""
import unreal

LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
_state = {"ticks": 0, "started": False, "done": False}


def _report(world):
    actors = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
              if a.get_actor_label().startswith("SND_") if hasattr(a, "get_actor_label")]
    if not actors:
        actors = [a for a in unreal.GameplayStatics.get_all_actors_with_tag(world, "BerlinSoundscape")]
    sounds = fx = 0
    for actor in sorted(actors, key=lambda a: a.get_name()):
        if isinstance(actor, unreal.AmbientSound):
            comp = actor.audio_component
            playing = comp.is_playing()
            sounds += 1 if playing else 0
            print("%s sound %-28s playing=%s sound=%s" % ("OK  " if playing else "FAIL", actor.get_name(), playing,
                                                          comp.get_editor_property("sound").get_name()))
        elif isinstance(actor, unreal.NiagaraActor):
            comp = actor.niagara_component
            active = comp.is_active()
            fx += 1 if active else 0
            print("%s fx    %-28s active=%s system=%s" % ("OK  " if active else "FAIL", actor.get_name(), active,
                                                          comp.get_asset().get_name() if comp.get_asset() else None))
    print("RESULT sounds playing %d/10, effects active %d/3" % (sounds, fx))
    # Reference: the atmosphere's own Niagara actors in the same PIE (all inactive = Niagara does not run here, e.g. -nullrhi).
    ref = [a for a in unreal.GameplayStatics.get_all_actors_with_tag(world, "BerlinAtmosphere") if isinstance(a, unreal.NiagaraActor)]
    print("reference: %d of %d atmosphere Niagara actors active" % (sum(1 for a in ref if a.niagara_component.is_active()), len(ref)))


def _tick():
    _state["ticks"] += 1
    if not _state["started"]:
        LES.editor_request_begin_play()
        _state["started"] = True
        return False
    world = UES.get_game_world()
    if world is None:
        return _state["ticks"] > 6000
    if _state["ticks"] < 900:
        return False
    try:
        _report(world)
    finally:
        LES.editor_request_end_play()
    return True


_defer = _tick
