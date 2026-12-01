"""Paths from every AIRPAD_Pad_* to each AirPatrol_South patrol point, per agent navmesh with its RTS nav filter
(no querier: the character result is the meaningful one; fences exclude characters, so they must use the exits).
Exec through berlin_editor_server (editor world)."""
import math
import unreal

W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
FILTERS = {a: unreal.load_class(None, '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C' % (n, n))
           for a, n in (('Character', 'Characters'), ('LightTank', 'LightTanks'), ('MediumTank', 'MediumTanks'),
                        ('HeavyTank', 'HeavyTanks'))}
navs = {}
for nav in unreal.GameplayStatics.get_all_actors_of_class(W, unreal.RecastNavMesh):
    key = next((a for a in ('LightTank', 'MediumTank', 'HeavyTank') if a in nav.get_name()), 'Character')
    navs.setdefault(key, nav)
acts = unreal.GameplayStatics.get_all_actors_of_class(W, unreal.Actor)
base = [a for a in acts if a.get_actor_label() == 'AirPatrol_South'][0]
origin = base.get_actor_location()
patrol = [origin + p for p in base.get_editor_property('patrol_points')]
landing = [origin + p for p in base.get_editor_property('landing_points')]
fails = 0
for i, start in enumerate(landing):
    row = []
    for agent, nav in sorted(navs.items()):
        for j, goal in enumerate(patrol[:2]):
            p = unreal.NavigationSystemV1.find_path_to_location_synchronously(W, start + unreal.Vector(0, 0, 30), goal,
                                                                            nav, FILTERS[agent])
            pts = list(p.get_editor_property('path_points')) if p else []
            ok = bool(pts) and not p.is_partial()
            length = sum((pts[k + 1] - pts[k]).length() for k in range(len(pts) - 1)) if pts else 0
            row.append('%s->P%d %s %.0fm' % (agent[:5], j, 'ok' if ok else 'FAIL', length / 100))
            fails += 0 if ok else 1
    print('landing %d (%.0f, %.0f): %s' % (i + 1, start.x, start.y, ', '.join(row)))
print('nav fails', fails)
