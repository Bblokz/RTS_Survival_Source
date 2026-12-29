"""One batch of game-camera pictures of the heath pieces on Ger_Velbert (saves nothing) -> V:/RR_Velbert/heath/ue_<tag>/"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Heath_Scratch"      # own copy, made and deleted by look.sh
import vel_pics
importlib.reload(vel_pics)
pc.open_map()
imp.run("heath")                                          # the newest placement, whatever terrain has saved
unreal.SystemLibrary.execute_console_command(pc.world(), "scalability 3")
_tag = os.environ.get("HEATH_TAG", "u1")
# name, x, y, arm, pitch, yaw (0 = north, the player's camera)
_V = [("hill1_close", -9600, -13500, 1300, 40, 0), ("ravine_north_wall", 9500, -900, 3000, 50, 0), ("stream_bed", 1500, -2600, 2600, 58, 0), ("burnt_foot", 1500, -32000, 3000, 55, 0),
      ("rad_field", 17600, -12000, 2600, 55, 0), ("hedge_field", -21200, 11500, 3000, 55, 0), ("bushes_heather", 21800, 26500, 2600, 55, 0), ("broom", -23245, 18929, 1800, 50, 0),
      ("rim1", 13900, -4600, 3600, 55, 0), ("rim2", 13800, 6500, 3600, 55, 0), ("rim3", 19300, 28500, 3600, 55, 0), ("rim_spur", 9800, -1700, 3000, 55, 0), ("rim_burnt", 18800, -26000, 3600, 55, 0),
      ("ramp1", -15600, -13800, 3600, 55, 0), ("ramp2", 16000, -11000, 3600, 55, 0), ("ravine1_bed", 1000, 0, 3000, 55, 0), ("zoom_moor", 14000, 15000, 3000, 58, 0), ("growth", -24000, -34200, 3000, 55, 0)]
_only = [q for q in os.environ.get('HEATH_ONLY', '').split(',') if q]
if any(a.get_actor_label().startswith('VEL_HEATH_Tree') for a in pc.all_actors()):
    _only = []                                              # everything is in the map: all views
_V = [v for v in _V if not _only or v[0] in _only]
_jobs = []
for n, x, y, arm, pitch, yaw in _V:
    at, p, w = vel_pics.orbit(x, y, pc.ground_z(x, y), arm, pitch, yaw)
    _jobs.append(("V:/RR_Velbert/heath/ue_%s/%s.png" % (_tag, n), at, p, w))
# the same two places again: what is only not loaded yet (landscape colour, first shaders) is right the second time
for n in ("ravine_north_wall", "rad_field"):
    _jobs += [("V:/RR_Velbert/heath/ue_%s/%s_again.png" % (_tag, n),) + j[1:] for j in _jobs if j[0].endswith("/%s.png" % n)]


def _day():
    """Neutral daylight on this throwaway copy: white sun and sky, same direction."""
    for a in pc.all_actors():
        k = a.get_class().get_name()
        if k == "DirectionalLight":
            c = a.get_component_by_class(unreal.DirectionalLightComponent)
            c.set_light_color(unreal.LinearColor(1.0, 0.97, 0.92, 1.0))
            c.set_intensity(5.0)
        elif k == "SkyLight":
            c = a.get_component_by_class(unreal.SkyLightComponent)
            c.set_light_color(unreal.LinearColor(1.0, 1.0, 1.0, 1.0))


_first = True
for n in ("burnt_foot", "ravine_north_wall", "rim_spur"):
    j = [q for q in _jobs if q[0].endswith("/%s.png" % n)]
    if j:
        _jobs.append(("V:/RR_Velbert/heath/ue_%s/day_%s.png" % (_tag, n),) + j[0][1:4] + ((_day,) if _first else ()))
        _first = False
os.makedirs('V:/RR_Velbert/heath/ue_%s' % _tag, exist_ok=True)
import json
json.dump({j[0].split('/')[-1][:-4]: [list(j[1]), j[2], j[3]] for j in _jobs}, open('V:/RR_Velbert/heath/ue_%s/cameras.json' % _tag, 'w'))
_defer = vel_pics.start(_jobs)
