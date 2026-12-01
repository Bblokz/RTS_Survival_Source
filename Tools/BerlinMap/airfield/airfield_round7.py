"""Round 7 (critic r6: pad 4's mast and crates pushed against the ruin beside it). Exec after airfield_build.py and
airfield_round3.py text (run_airfield.py r7): pad 4's kit moves to the open row end past pad 4, and the supply block in
the pad 4-3 gap goes (that gap's north-east side is all half-house ruin E7_0437)."""
import math
import unreal


def move_group(prefixes, along, across):
    acts = [a for a in all_actors() if a.get_actor_label().startswith(prefixes)]
    if not acts:
        return 0
    cx = sum(a.get_actor_location().x for a in acts) / len(acts)
    cy = sum(a.get_actor_location().y for a in acts) / len(acts)
    x, y = row_point(along, across)
    shift = unreal.Vector(x - cx, y - cy, 0.0)
    for a in acts:
        a.set_actor_location(a.get_actor_location() + shift, False, False)
    return len(acts)


def run_round7():
    end = PAD_ALONG[4] - PAD_HALF - 450.0
    moved = move_group(('AF_Kit_Mast_4', 'AF_Kit_Obstruction_4'), end, PAD_ACROSS + 700.0)
    moved += move_group(('AF_Kit_Pallet_4', 'AF_Kit_Drum_4_'), end, PAD_ACROSS - 700.0)
    gone = 0
    for a in all_actors():
        if a.get_actor_label().startswith('AF_Supply_0_'):
            actors_sub().destroy_actor(a)
            gone += 1
    print('round 7: moved %d pad-4 kit actors to the row end, removed %d gap-0 supply actors' % (moved, gone))


run_round7()
