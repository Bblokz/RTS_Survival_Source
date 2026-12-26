"""Second part of run_repair.sh: takes away the named things of repairs_r6.json and nothing else. Counts first: with any other number it stops before the first removal."""
before, near = census(), cover_near()
if before["actors"] != TODO["actors"]:            # an editor that does not know a class loses its actors in the load, and the save would lose them for good
    raise RuntimeError("STOP: %d actors loaded, the saved map has %d" % (before["actors"], TODO["actors"]))
found = find()
for kind, text, *_ in found:
    print("  %-6s %s" % (kind, text))
have = {k: sum(1 for f in found if f[0] == k) for k in ("plant", "front", "cover")}
if have != TODO["want"]:
    raise RuntimeError("STOP, nothing removed, nothing saved: found %s, wanted %s" % (have, TODO["want"]))
groups = {}
for kind, text, actor, comp, i in found:
    if comp is None:
        pc.actors_sub().destroy_actor(actor)
    else:
        groups.setdefault(comp.get_path_name(), (actor, comp, []))[2].append(i)
for actor, comp, index in groups.values():
    actor.modify(); comp.modify()
    for i in sorted(index, reverse=True):
        if not comp.remove_instance(i):
            raise RuntimeError("instance %d of %s was not removed: nothing saved" % (i, actor.get_actor_label()))
after = census()
print("removed %d; actors %d -> %d, instances %d -> %d" % (len(found), before["actors"], after["actors"], before["instances"], after["instances"]))
if before["actors"] - after["actors"] != have["cover"] or before["instances"] - after["instances"] != have["plant"] + have["front"] or find():
    raise RuntimeError("the map lost another number than wanted: nothing saved")
for k, v in cover_near().items():
    print("cover %s: %d before, %d now: %s" % (k, len(near[k]), len(v), ", ".join(v)))
pc.rebuild_navigation()
_t = time.time()
while pc.nav_busy() and time.time() - _t < 120:
    time.sleep(1)
if pc.nav_busy():
    raise RuntimeError("the navmesh is still being built: nothing saved")
print("navmesh rebuilt after loading: heavy tank can stand at %d of %d points beside street walls" % (heavy_on_walls(), len(_points)))
_tag = "r6_repaired" if REAL else "r6_copy"
_bad = warsaw_nav_check.run(_tag)
warsaw_nav_check.grid(_tag)
_new = open(pc.WORK + _tag + "/nav.txt").read()
_changed = [(q, r) for q, r in zip(BASE_TABLE.splitlines(), _new.splitlines()) if q != r]
for q, r in _changed:
    print("CHANGED  before:", q, "\n         after: ", r)
def _metres(row):
    return [None if "NO PATH" in row[i:i + 26] or "/" not in row[i:i + 26] else int(row[i:i + 26].split("/")[0]) for i in range(26, 130, 26)]
_free = tuple(TODO["may_shorten"])
def _allowed(q, r):
    """Only the ways named in the list may change, and only by getting shorter."""
    if not q.startswith(_free) or not r.startswith(_free):
        return False
    return all(b == a or (a is not None and b is not None and b <= a) or (a is None and b is not None) for a, b in zip(_metres(q), _metres(r)))
_wrong = [r for q, r in _changed if not _allowed(q, r) and not (r.startswith("corners over") and any(_allowed(*c) for c in _changed))]
if len(BASE_TABLE.splitlines()) != len(_new.splitlines()) or _wrong or _bad > BASE_BAD:
    raise RuntimeError("the navigation table changed in another way than allowed: nothing saved: %s" % _wrong)
print("navigation table: %d lines changed, all allowed; not as wanted: %d and %d" % (len(_changed), BASE_BAD, _bad))
_lane, _worse = lane(), []
for k in _lane:
    print("lane behind the second way, %-11s metres to the vault %s -> %s, free width %.1f -> %.1f m" % (k, *[[None if m is None else round(m, 1) for m in w[k][0]] for w in (BASE_LANE, _lane)], BASE_LANE[k][1], _lane[k][1]))
    _worse += [k for a, b in zip(BASE_LANE[k][0], _lane[k][0]) if a is not None and (b is None or b > a + 0.1)]
if _worse:
    raise RuntimeError("the lane behind the second way got longer or closed for %s: nothing saved" % _worse)
if len(found) != sum(TODO["want"].values()):
    raise RuntimeError("another number of things: nothing saved")
if REAL:
    import warsaw_save_guard
    if os.path.getmtime(pc.UMAP) != _stamp:
        raise RuntimeError("the map file changed while this ran: nothing saved")
    _go, _why = warsaw_save_guard.allowed(own_handle=True)
    print("before the save:", "GO" if _go else "NO", _why)
    if not _go:
        raise RuntimeError("not allowed to save now: nothing saved")
    pc.save_map()
else:
    if pc.nav_busy() or not unreal.EditorLoadingAndSavingUtils.save_map(pc.world(), COPY):
        raise RuntimeError("the changed copy was not saved")
    if os.path.getmtime(pc.UMAP) != _stamp:
        raise RuntimeError("THE REAL MAP FILE CHANGED")
    json.dump({"map_time": _stamp, "tested": time.strftime("%Y-%m-%d %H:%M:%S"), "census": after, "want": TODO["want"]}, open(PASSED + ".part", "w"))
    print("copy saved: %.1f MB, real map %.1f MB, not touched" % (os.path.getsize(COPY_FILE) / 1e6, os.path.getsize(pc.UMAP) / 1e6))
