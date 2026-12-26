"""Nothing of another team gets lost when the terrain is built again.
snapshot() right after the map is opened; restore() after the build: house tags and attachments that went with the old CITY_ actors come back; check() compares and writes <tag>/others_check.json.
Everything whose label does not start with one of MINE belongs to others.  An actor that is missing, or stands elsewhere, and is not named in Saved/Paris/terrain/others_allowed.json
(label -> reason; shown to the coordinator) stops the save: PARIS_NOSAVE is set."""
import json, os, unreal
import paris_common as pc
MINE = ("CITY_", "RES_", "PNAV_", "FILL_", "BACK_", "YARD_", "FOOT_", "BELT_", "KERB_", "ROAD_", "END_", "MON_", "EDGE_", "MARK_", "RIM_", "STRIP_", "STONE_", "HAZE_", "RVT_Env", "SKIRT_", "PARIS_", "GREY_")
BEFORE = {}


def _state():
    out, seen = {}, {}
    for a in pc.all_actors():
        n = a.get_actor_label()
        if n.startswith("RTS_BP_NavBlocker"):                                        # parts of the bridges and landmarks: they get a new number each time, so their place is their name
            q, up0 = a.get_actor_location(), a.get_attach_parent_actor(); n = "RTS_BP_NavBlocker@%s,%d,%d,%d" % (a.get_class().get_name(), round(q.x / 10.0), round(q.y / 10.0), round(q.z / 10.0))
            if up0 is not None and up0.get_actor_label().startswith("CITY_"): n = "CITY_" + n        # the closed ground under a camouflage net of mine
        seen[n] = seen.get(n, 0) + 1
        p, r, up = a.get_actor_location(), a.get_actor_rotation(), a.get_attach_parent_actor()
        out[n if seen[n] == 1 else "%s#%d" % (n, seen[n])] = dict(at=[p.x, p.y, p.z], turn=[r.pitch, r.yaw, r.roll], size=a.get_actor_scale3d().x, cls=a.get_class().get_name(), up=up.get_actor_label() if up else "",
                                                                     hosts=[str(t) for t in a.get_editor_property("tags") if str(t).startswith("SpotHost_PAR")])
    return out


def snapshot():
    BEFORE.clear(); BEFORE.update(_state())
    return len(BEFORE)


def restore():
    actors, faults, tags, ties = {a.get_actor_label(): a for a in pc.all_actors()}, [], 0, 0
    for n, old in BEFORE.items():
        a = actors.get(n)
        if old["hosts"]:
            if a is None or (a.get_actor_location() - unreal.Vector(*old["at"])).length() > 5.0:
                faults.append("house %s with %s is gone or moved" % (n, old["hosts"])); continue
            have = [str(t) for t in a.get_editor_property("tags")]
            new = [t for t in old["hosts"] if t not in have]
            if new:
                a.set_editor_property("tags", have + new); tags += len(new)
    keep = unreal.AttachmentRule.KEEP_WORLD
    for n, old in BEFORE.items():
        a, up = actors.get(n), actors.get(old["up"])
        if old["up"] and not n.startswith(MINE) and a is not None and a.get_attach_parent_actor() != up:
            if up is None: faults.append("%s: %s is gone" % (n, old["up"])); continue
            a.attach_to_actor(up, "", keep, keep, keep, False); ties += 1
    return dict(tags=tags, ties=ties, faults=faults)


def check(tag):
    now, old = {n: v for n, v in _state().items() if not n.startswith(MINE)}, {n: v for n, v in BEFORE.items() if not n.startswith(MINE)}
    far = lambda a, b: max(max(abs(p - q) for p, q in zip(a["at"], b["at"])), 10.0 * max(abs((p - q + 180.0) % 360.0 - 180.0) for p, q in zip(a["turn"], b["turn"])), 100.0 * abs(a["size"] - b["size"]))
    res = dict(before=len(old), after=len(now), missing=sorted(n for n in old if n not in now), new=sorted(n for n in now if n not in old),
               moved={n: [[round(v) for v in old[n]["at"]], [round(v) for v in now[n]["at"]]] for n in old if n in now and far(old[n], now[n]) > 2.0},
               loose=sorted(n for n in old if n in now and old[n]["up"] != now[n]["up"]), other_class=sorted(n for n in old if n in now and old[n]["cls"] != now[n]["cls"]))
    path = pc.WORK + "others_allowed.json"
    allowed = json.load(open(path)) if os.path.exists(path) else {}
    res["not_allowed"] = [n for n in res["missing"] + sorted(res["moved"]) + res["loose"] + res["other_class"] if n not in allowed]
    res["allowed"] = allowed
    os.makedirs(pc.WORK + tag, exist_ok=True)
    json.dump(res, open(pc.WORK + tag + "/others_check.json", "w"), indent=1)
    if res["not_allowed"] or not old:
        os.environ["PARIS_NOSAVE"] = "1"
    return res
