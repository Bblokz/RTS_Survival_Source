"""show.py <living 1|0> <smoke 1|0>   inside a running game: show or hide the set, with its ticks (for map_game.sh cost)."""
import sys, unreal
want, n = {"WAR_LCT_": sys.argv[-2] == "1", "WAR_ATM_": sys.argv[-1] == "1"}, 0
for w in unreal.ObjectIterator(unreal.World):
    if not unreal.GameplayStatics.get_player_controller(w, 0): continue
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        on = want.get(a.get_actor_label()[:8])
        if on is None: continue
        a.set_actor_hidden_in_game(not on); n += 1
        if "Flock" in a.get_class().get_name(): a.set_actor_tick_enabled(on)
        for c in a.get_components_by_class(unreal.NiagaraComponent): c.set_paused(not on)
unreal.log("WARLCT show %s actors %d" % (want, n))
