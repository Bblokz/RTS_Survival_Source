"""New Soviet positions, second part: navigation against the table of the saved map, then the save (copy, or the map itself after a passed copy)."""
pc.rebuild_navigation(); _t = time.time()
while pc.nav_busy() and time.time() - _t < 200: time.sleep(1)
if pc.nav_busy(): raise RuntimeError("the navmesh is still being built: nothing saved")
_tag = "def_real" if REAL else "def_copy"
_bad = warsaw_nav_check.run(_tag); warsaw_nav_check.grid(_tag)
_old = open(pc.WORK + "r6_repaired/nav.txt").read().splitlines(); _new = open(pc.WORK + _tag + "/nav.txt").read().splitlines()
def _metres(row): return [None if "NO PATH" in row[i:i + 26] or "/" not in row[i:i + 26] else int(row[i:i + 26].split("/")[0]) for i in range(26, 130, 26)]
_lost = []
_old = [q for q in _old if "/" in q]; _new = [r for r in _new if "/" in r]      # routes only: the lines of remarks shift
for q, r in zip(_old, _new):
    if q != r: print("CHANGED  before:", q, "\n         after: ", r)
    try:
        for a, b in zip(_metres(q), _metres(r)):
            if a is not None and (b is None or b > a * 1.10 + 5): _lost.append(r[:26])
    except ValueError: pass
print("not as wanted: %d; rows %d and %d; lost or more than 10 %% longer: %s" % (_bad, len(_old), len(_new), _lost))
for k, v in lane().items(): print("lane behind the second way", k, v)
# seats: what stands on the pieces' places
_low = []
for a in pc.all_actors():
    if a.get_actor_label().startswith("WAR_DEF_") and not a.get_class().get_name().startswith("TargetPoint"):
        p = a.get_actor_location(); g = pc.ground_z(p.x, p.y)
        if abs(p.z - g) > 5: _low.append(a.get_actor_label())
print("pieces not on the ground:", _low)
if len(_old) != len(_new) or _lost: raise RuntimeError("ways lost: nothing saved")
if REAL:
    import warsaw_save_guard
    if os.path.getmtime(pc.UMAP) != _stamp: raise RuntimeError("the map file changed while this ran: nothing saved")
    _go, _why = warsaw_save_guard.allowed(own_handle=True); _t = time.time()
    while not _go and time.time() - _t < 600: time.sleep(10); _go, _why = warsaw_save_guard.allowed(own_handle=True)      # a game of the mission team lets go of the file when it ends
    print("before the save:", "GO" if _go else "NO", _why)
    if not _go: raise RuntimeError("not allowed to save now: nothing saved")
    pc.save_map()
else:
    if not unreal.EditorLoadingAndSavingUtils.save_map(pc.world(), COPY): raise RuntimeError("the changed copy was not saved")
    if os.path.getmtime(pc.UMAP) != _stamp: raise RuntimeError("THE REAL MAP FILE CHANGED")
    json.dump({"map_time": _stamp, "tested": time.strftime("%Y-%m-%d %H:%M:%S"), "census": census(), "want": TODO["want"]}, open(PASSED + ".part", "w"))
    print("copy saved")
