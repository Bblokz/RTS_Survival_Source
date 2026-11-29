"""Nav check for the ridge town (exec'd in the throwaway editor after rear_lib + town_build): rebuilds the navmesh, then
for every nav agent paths from the plain in front of the gate to both ridge tops (by their ramps) and the far end of
the east street, from the farm up the farm lane, from the T-26 spawns out along the convoy road, to the StuG, and
checks that nothing paths off the map over the ridge."""
import time
unreal.SystemLibrary.execute_console_command(world(), 'RebuildNavigation')
STATE = {'t0': time.time()}
GATE = (-5780.0, -14500.0)
REACH = [  # (name, start, target)
    ('gate->east_top', GATE, (1500.0, -20900.0)),
    ('gate->east_street_end', GATE, (6000.0, -20850.0)),
    ('gate->west_top', GATE, (-11000.0, -20900.0)),
    ('farm->west_top', (-15300.0, -17700.0), (-11500.0, -20800.0)),
    ('gate->stug', GATE, (-2300.0, -20700.0)),
    ('t26_south->plain', (-6180.0, -23500.0), (-5780.0, -14000.0)),
    ('t26_north->plain', (-5380.0, -21900.0), (-5780.0, -14000.0)),
    ('convoy_entry->crossing', (-5780.0, -24300.0), (-5780.0, -16300.0)),
    ('south_of_base->east_top', (-1200.0, -12000.0), (1500.0, -20900.0)),
]
FORBIDDEN = [((1500.0, -22300.0), (1500.0, -25050.0)), ((-11000.0, -22300.0), (-11000.0, -25050.0)),
             ((5300.0, -22500.0), (5300.0, -25050.0))]


def _navs():
    return {a.get_actor_label(): a for a in all_actors() if a.get_class().get_name() == 'RecastNavMesh'}


def _path(nav, s, t):
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(
        world(), unreal.Vector(s[0], s[1], gz(*s) + 50.0), unreal.Vector(t[0], t[1], gz(*t) + 50.0), nav)
    return p.get_editor_property('path_points') if p else []


def _run():
    if not nav_ready() or time.time() - STATE['t0'] < 5:
        return False
    fails = 0
    for label, nav in sorted(_navs().items()):
        for name, s, t in REACH:
            pts = _path(nav, s, t)
            ok = bool(pts) and math.hypot(pts[-1].x - t[0], pts[-1].y - t[1]) < 600.0
            length = sum(math.hypot(b.x - a.x, b.y - a.y) for a, b in zip(pts[:-1], pts[1:])) / 100.0
            fails += not ok
            print('%-24s %-24s %s len %.0f m end %s' % (label, name, 'OK' if ok else 'FAIL', length,
                                                        ('(%.0f,%.0f)' % (pts[-1].x, pts[-1].y)) if pts else '-'))
        for s, t in FORBIDDEN:
            pts = _path(nav, s, t)
            leaked = bool(pts) and math.hypot(pts[-1].x - t[0], pts[-1].y - t[1]) < 600.0
            fails += leaked
            print('%-24s edge %s->%s %s' % (label, s, t, 'LEAK' if leaked else 'OK (blocked)'))
    print('NAV FAILS %d' % fails)
    return True


_defer = _run
