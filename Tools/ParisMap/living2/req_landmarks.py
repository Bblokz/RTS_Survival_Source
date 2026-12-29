"""Reads every actor of the map that can take damage and says what its Blueprint does at zero health. Changes nothing. Result: Saved/Paris/living2/landmarks.json"""
import collections, json, unreal
rows, n = {}, collections.Counter()
def g(o, k):
    try: return o.get_editor_property(k)
    except Exception: return None      # noqa: BLE001
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    tags = [str(t) for t in a.get_editor_property("tags")]; dest = isinstance(a, unreal.DestructableEnvActor); l = a.get_actor_label()
    if not dest and not any(t.startswith("SpotHost_PARLIV") for t in tags): continue
    c = a.get_class().get_name(); n[c] += 1
    if c in rows and not l.startswith(("PAR_ARCINV", "PAR_LANDMARKS", "PAR_TOWER", "PAR_SEINE", "PAR_CATACOMBS_St")): continue
    q = a.get_actor_bounds(True)[1]
    rows.setdefault(c, {"label": l, "native": [str(k) for k in ("DestructableEnvActor",) if dest], "health": g(a, "Health"), "cdo_health": g(unreal.get_default_object(a.get_class()), "Health"), "less": g(a, "DamageReduction"),
        "SinkOnDeath": g(a, "SinkOnDeath"), "LeaveRemnant": g(a, "LeaveRemnant"), "box_m": [round(v / 50, 1) for v in (q.x, q.y, q.z)], "hosts": [t for t in tags if t.startswith("SpotHost_")],
        "holes": [(h.get_name(), round(g(g(h, "HoleSettings"), "MaxHiddenShareWhileAlive") or 0, 3), g(g(h, "HoleSettings"), "MaxHoleRadius"), str(g(g(h, "GridSettings"), "GridAxis")), [m.get_name() for m in (g(h, "DamagedMaterials") or []) if m], g(g(h, "CollapseSettings"), "CollapseIntoChunksOnDeath")) for h in a.get_components_by_class(unreal.WallHoleDamageComponent)]})
json.dump({c: dict(r, count=n[c]) for c, r in rows.items()}, open("D:/UE5Projects/RTS_Survival/Saved/Paris/living2/landmarks.json", "w"), indent=1, default=str); print("classes", len(rows), "actors", sum(n.values()))
