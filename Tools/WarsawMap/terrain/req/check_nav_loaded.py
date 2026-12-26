# after load.py in a fresh editor: is the saved navmesh there, without building it again?
print("building:", pc.nav_busy())
_navs, _f = warsaw_nav_check.navs_and_filters()
_a, _b = pc.feature("hq")["points"][0], pc.feature("ford_e")["points"][0]
for _k, _n in _navs.items():
    _q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), warsaw_nav_check._point(_a), _n, None, unreal.Vector(80, 80, 250))
    _near = (_a[0] - 5000.0, _a[1] - 4000.0)
    print(_k, "hq on mesh:", _q, "| short 64 m:", warsaw_nav_check._find(_n, _f[_k], _a, _near), "| direct to ford:", warsaw_nav_check._find(_n, _f[_k], _a, _b))
    _r = unreal.NavigationSystemV1.find_path_to_location_synchronously(pc.world(), warsaw_nav_check._point(_a), warsaw_nav_check._point(_b), _n, _f[_k])
    print("   direct: valid", _r.is_valid(), "partial", _r.is_partial(), "points", len(_r.path_points), "length", _r.get_path_length())
warsaw_nav_check.run("r1_loaded")
