# The editor regrows the navmesh on its own after a load, and a save during that drops tiles: build, test and save in one go.
import os
_tag = os.environ.get("VELBERT_TAG", "r1")
for _a in pc.all_actors():                       # stale Nanite data shows black or wrong ground: off and on again before the save
    if isinstance(_a, unreal.Landscape) and _a.get_editor_property("enable_nanite"):
        _a.set_editor_property("enable_nanite", False); _a.set_editor_property("enable_nanite", True)
pc.rebuild_navigation()
_bad = vel_nav_check.run(_tag)
vel_nav_check.grid(_tag)
if os.environ.get('VELBERT_BEFORE'):
    import vel_round_gate; vel_round_gate.check(_tag, os.environ['VELBERT_BEFORE'], _bad)
if os.environ.get('VELBERT_NOSAVE'):
    print('trial: map not saved')
else:
    pc.save_assets()                             # first the materials: a map saved beside old materials shows something nobody has tested
    if pc.UNSAVED:
        raise RuntimeError("FAILED, map NOT saved: another process holds " + ", ".join(a.get_name() for a in pc.UNSAVED))
    pc.save_map()
print("MISSING ASSETS:", sorted(pc.MISSING) if pc.MISSING else "none")
