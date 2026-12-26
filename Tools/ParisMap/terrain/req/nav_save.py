# The editor regrows the navmesh on its own after a load, and a save during that drops tiles: build, test and save in one go.
# A delivered bridge that stays closed is replaced by the plain grey deck, so the map is never saved without its crossings.
import os, json
_tag = os.environ.get("PARIS_TAG", "r1")
pc.rebuild_navigation()
_bad = paris_nav_check.run(_tag)
_broken = paris_nav_check.broken_crossings()
if _broken:
    exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/req/deck_probe.py").read())
    _probe()
    for _name in _broken: pm.grey_crossing(_name)
    pc.rebuild_navigation()
    _bad = paris_nav_check.run(_tag)
print("crossings replaced by grey decks:", _broken, "still broken:", paris_nav_check.broken_crossings())
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/req/crown_check.py").read())
paris_nav_check.lane_check(_tag)
if os.environ.get('PARIS_NOSAVE'):
    print('trial: map not saved')
else:
    pc.save_map()
    pc.save_assets()
