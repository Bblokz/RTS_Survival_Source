"""New Soviet positions, first part (run_defences.sh): opens the copy or the map and places the package 'defences' before the first viewport tick."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/repair_open.py", encoding="utf-8").read())
DEF_BEFORE = census()
if DEF_BEFORE["actors"] != 3527:      # the map of 25 December 23:37, which has the first version of these positions
    raise RuntimeError("STOP: %d actors loaded, the saved map has 3527" % DEF_BEFORE["actors"])
def _list():        # path: (label, path of the actor that brought it along, or None)
    return {a.get_path_name(): (a.get_actor_label(), a.get_parent_actor().get_path_name() if a.get_parent_actor() else None) for a in pc.all_actors()}
_old = _list()
_mine = sum(1 for v in _old.values() if v[1] is None and v[0].startswith("WAR_DEF_"))      # first version, placed anew by the import
_ok = imp.run("defences")
DEF_AFTER = census()
_n = len(json.load(open(pc.ROOT + "Saved/Warsaw/defences/placement.json"))["actors"]); _r = _mine + len(json.load(open(pc.ROOT + "Saved/Warsaw/defences/remove.json"))["actors"]) - len(json.load(open(pc.ROOT + "Saved/Warsaw/defences/design_2337.json"))["removed"])      # those of the first version are gone already
_now = _list()
_in = {p: v for p, v in _now.items() if p not in _old}; _out = {p: v for p, v in _old.items() if p not in _now}      # guns of pits and blockers of hedgehogs come and go with their piece
_top_in, _top_out = [v[0] for v in _in.values() if v[1] is None], [v[0] for v in _out.values() if v[1] is None]
_strange = [v for v in _in.values() if v[1] and v[1] not in _in] + [v for v in _out.values() if v[1] and v[1] not in _out] + [l for l in _top_in if not l.startswith("WAR_DEF_")]
print("actors %d -> %d; pieces in %d of %d, out %d of %d; brought along in %d, out %d; strange %s" % (len(_old), len(_now), len(_top_in), _n, len(_top_out), _r, len(_in) - len(_top_in), len(_out) - len(_top_out), _strange))
if not _ok or _strange or len(_top_in) != _n or len(_top_out) != _r:
    raise RuntimeError("not placed as listed: nothing saved")
