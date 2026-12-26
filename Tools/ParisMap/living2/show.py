"""show.py 1|0|2|3   inside a running game, for the cost measurement (cost.sh). 1 = all of this set, birds with their new materials; 0 = all hidden, ticks off;
2 = all, birds in the shared material (what the flock Blueprints of 25 Dec 08:16 really drew; the saved old files are in Saved/Paris/living2/before_birds); 3 = all but the flocks."""
import sys, unreal
mode = sys.argv[-1]; n = 0; M = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/Materials/MI_PAR_LIV2_"; D = "/Game/RTS_Survival/Blueprints/Environment/Animated/Birds/DesertFlocks/"
LOOK = {"Pigeons": (D + "Dove/MI_Dove_VAT", M + "PigeonFlight"), "River": (D + "Dove/MI_Dove_VAT", M + "RiverFlight"), "Stork": (M + "StorkParis", M + "StorkParis")}
looks = set()
for w in unreal.ObjectIterator(unreal.World):
    if not unreal.GameplayStatics.get_player_controller(w, 0): continue
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        if not a.get_actor_label().startswith("PAR_LIV2_"): continue
        kind = a.get_class().get_name(); flock = kind.startswith("BP_PAR_LIV2_Flock"); on = mode in "12" or (mode == "3" and not flock)
        a.set_actor_hidden_in_game(not on); a.set_actor_tick_enabled(on and flock); n += 1
        if flock and on: c = a.get_editor_property("BirdInstances"); c.set_material(0, unreal.load_asset(LOOK[kind[len("BP_PAR_LIV2_Flock"):-2]][mode == "1"])); looks.add(c.get_material(0).get_name())
unreal.log("PARLIV2 show %s actors %d birds %s" % (mode, n, sorted(looks)))
