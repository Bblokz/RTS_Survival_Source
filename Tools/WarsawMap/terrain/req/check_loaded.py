# after load.py in a fresh editor: what the saved map holds, and one path per class
import collections
_n = collections.Counter(a.get_actor_label().split("_")[0] for a in pc.all_actors())
print("actors", sum(_n.values()), dict(_n.most_common(20)))
_navs, _f = warsaw_nav_check.navs_and_filters()
for _k in _navs: print(_k, warsaw_nav_check._find(_navs[_k], _f[_k], pc.feature("hq")["points"][0], pc.feature("ford_e")["points"][0]))
_l = [a for a in pc.all_actors() if isinstance(a, unreal.Landscape)]
print("landscape", len(_l), _l[0].get_actor_label(), _l[0].get_editor_property("landscape_material").get_name())
