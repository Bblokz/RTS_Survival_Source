"""landmarks_game_damage.py <n>   inside the running game (nothing is saved). Called once per camera; the n-th call damages the landmarks:
each wall section gets one test hit, the towers drop to 45 percent health, so that all loose parts fall."""
import math
import sys

import unreal

V = unreal.Vector
unreal._lmk_calls = getattr(unreal, '_lmk_calls', 0) + 1


def hit(a):
    done = 0
    x, y, ground = (lambda p: (p.x, p.y, p.z))(a.get_actor_location())
    for h in a.get_components_by_class(unreal.WallHoleDamageComponent):
        name = str(h.get_editor_property('WallMeshComponentName'))
        mesh = [m for m in a.get_components_by_class(unreal.StaticMeshComponent) if m.get_name() == name][0]
        o = unreal.SystemLibrary.get_component_bounds(mesh)[0]
        tries = [(zz, ang, off) for zz in (450, 250, 700) for ang in (180, 90, 0, 270) for off in (0, 170, -260, 420)]
        got = 0
        for zz, ang, off in tries:
            d = V(math.cos(math.radians(ang)), math.sin(math.radians(ang)), -0.05)
            start = V(o.x - d.y * off, o.y + d.x * off, ground + zz) - d * 5000
            r = mesh.line_trace_component(start, start + d * 10000, False, False, False)
            if r and h.debug_fire_test_hit(r[0], d, 88.0) > 0:
                got += 1
                if got == 2:
                    break
        done += got > 0
    return done


if unreal._lmk_calls == int(sys.argv[-1]):
    for w in unreal.ObjectIterator(unreal.World):
        if not unreal.GameplayStatics.get_player_controller(w, 0):
            continue
        for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
            n = a.get_class().get_name()
            if n in ('BP_WAR_RoyalCastle_C', 'BP_WAR_GrandTheatre_C', 'BP_WAR_Prudential_C', 'BP_WAR_CentralStation_C'):
                holes = hit(a)
                unreal.GameplayStatics.apply_damage(a, a.get_editor_property('Health') - 0.45 * a.get_max_health(), None, None, unreal.DamageType)
                unreal.log('WLMG %s sections with a hole %d, health %.0f' % (n, holes, a.get_editor_property('Health')))
