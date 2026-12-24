"""Applies strokes.json (emptypaint_gen.py) in the throwaway editor; exec after rear_lib. Never saves.

STROKES = path, FIRST/LAST = slice of the list. Paint only: the spline sits at z 3000 with lower-only, so heights stay.
"""
import json
import time

_infos = dict(zip(LAYER_NAMES, layer_infos()))
_land = landscape()
# A layer the landscape does not list is painted and saved, but the next load removes it ("Removed unused layer
# weightmap") and its cells fall back to Sand. target_layers cannot be set, but the map it returns is live.
_listed = _land.get_editor_property('target_layers')
for _name in LAYER_ASSETS:
    if _name not in [str(k) for k in _listed.keys()]:
        _entry = unreal.LandscapeTargetLayerSettings()
        _entry.set_editor_property('layer_info_obj', _infos[_name])
        _listed[_name] = _entry
    _back = {str(k): v.get_editor_property('layer_info_obj') for k, v in
             _land.get_editor_property('target_layers').items()}
    assert _back.get(_name) == _infos[_name], 'layer not registered: ' + _name
_todo = json.load(open(STROKES))['strokes'][FIRST:LAST]
_t0 = time.time()
for _name, _y, _x0, _x1 in _todo:
    _sp = unreal.new_object(unreal.SplineComponent)
    _sp.clear_spline_points(False)
    for _x in (_x0, _x1):
        _sp.add_spline_point(unreal.Vector(_x, _y, 3000.0), unreal.SplineCoordinateSpace.LOCAL, False)
    _sp.update_spline()
    _land.editor_apply_spline(_sp, 50.0, 50.0, 90.0, 90.0, 0.0, 0.0, max(4, int((_x1 - _x0) / 100.0)),
                              False, True, _infos[_name])
print('painted %d strokes in %.1f s' % (len(_todo), time.time() - _t0))
