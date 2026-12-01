"""Where do the air patrol's paths (every landing point -> every patrol point, every agent) cross the AF_Fence lines
and the AF_ props? Exec through berlin_editor_server after airfield_build.py's text (needs row_point/ROW_*)."""
import math
import unreal

W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
FILTERS = {a: unreal.load_class(None, '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C' % (n, n))
           for a, n in (('Character', 'Characters'), ('LightTank', 'LightTanks'), ('MediumTank', 'MediumTanks'),
                        ('HeavyTank', 'HeavyTanks'))}


def to_row(x, y):
    r = math.radians(ROW_YAW)
    dx, dy = x - ROW_ORIGIN[0], y - ROW_ORIGIN[1]
    return dx * math.cos(r) + dy * math.sin(r), -dx * math.sin(r) + dy * math.cos(r)


navs = {}
for nav in unreal.GameplayStatics.get_all_actors_of_class(W, unreal.RecastNavMesh):
    navs.setdefault(next((a for a in ('LightTank', 'MediumTank', 'HeavyTank') if a in nav.get_name()), 'Character'), nav)
acts = unreal.GameplayStatics.get_all_actors_of_class(W, unreal.Actor)
fence_spans = []
props = []
for a in acts:
    label = a.get_actor_label()
    if label.startswith('AF_Fence_'):
        o, e = a.get_actor_bounds(False)
        al, ac = to_row(o.x, o.y)
        fence_spans.append((ac, al - 250.0, al + 250.0, label))
    elif label.startswith(('AF_Kit_Pallet', 'AF_Kit_Mast', 'AF_Supply_', 'AF_Yard_', 'AF_EndFlag')):
        o, e = a.get_actor_bounds(False)
        if max(e.x, e.y) < 800:
            props.append((o.x, o.y, max(e.x, e.y) + 60.0, label))
base = [a for a in acts if a.get_actor_label() == 'AirPatrol_South'][0]
origin = base.get_actor_location()
patrol = [origin + p for p in base.get_editor_property('patrol_points')]
landing = [origin + p for p in base.get_editor_property('landing_points')]
crossings = {}
prop_hits = {}
for i, start in enumerate(landing):
    for agent in ('LightTank', 'MediumTank', 'HeavyTank', 'Character'):
        for j, goal in enumerate(patrol):
            g = unreal.NavigationSystemV1.project_point_to_navigation(W, goal, navs[agent], None,
                                                                      unreal.Vector(800, 800, 400)) or goal
            p = unreal.NavigationSystemV1.find_path_to_location_synchronously(W, start + unreal.Vector(0, 0, 30), g,
                                                                            navs[agent], FILTERS[agent])
            pts = list(p.get_editor_property('path_points')) if p else []
            for k in range(len(pts) - 1):
                a, b = pts[k], pts[k + 1]
                n = max(1, int((b - a).length() / 40.0))
                for s in range(n + 1):
                    q = a + (b - a) * (s / n)
                    al, ac = to_row(q.x, q.y)
                    for fac, a0, a1, label in fence_spans:
                        if abs(ac - fac) < 50.0 and a0 <= al <= a1:
                            crossings.setdefault(label, set()).add('%s L%d->P%d' % (agent[:5], i + 1, j))
                    for px, py, r, label in props:
                        if math.hypot(q.x - px, q.y - py) < r:
                            prop_hits.setdefault(label, set()).add('%s L%d->P%d' % (agent[:5], i + 1, j))
print('fence pieces crossed:', len(crossings))
for label in sorted(crossings):
    print('  ', label, sorted(crossings[label]))
print('props on paths:', len(prop_hits))
for label in sorted(prop_hits):
    print('  ', label, sorted(prop_hits[label])[:6])
