"""SK_Domruine pathing fixes, applied in place to the open map (2026-12-09 QA: invisible blockers, units stuck).

Every fix touches only the components it names and leaves actor placement alone, so the owner's hand edits survive
(no step that re-places actors). Each fix is idempotent and returns what it changed.

    import dom_pathing_fixes as F; F.land()      # apply + check + one save of the map package only
Any editor that has SK_Domruine loaded holds the .umap open, so a save from a second editor fails (error 32): land
from the one editor that has the map open, or from a throwaway (`sh dom_editor_nullrhi.sh`) once no other editor has it.
Tests: dom_blocker_audit.py (inventory, raster, sweeps) and dom_drive_test.py (real units in PIE).
"""
import unreal as u


def _actors():
    return u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()


def fix_scare_cards():
    """Mist sheets and stained-glass shaft cards (DOM_Scare_*): engine Plane meshes that kept the BlockAll profile,
    so every sheet (a 72 cm high slab up to 246 m long) and shaft card was an invisible wall to soldiers and hulls."""
    n = 0
    for a in _actors():
        if not a.get_actor_label().startswith("DOM_Scare_"):
            continue
        for c in a.get_components_by_class(u.StaticMeshComponent):
            if str(c.get_collision_profile_name()) == "NoCollision" and \
                    c.get_collision_enabled() == u.CollisionEnabled.NO_COLLISION:
                continue
            c.modify()
            c.set_collision_profile_name("NoCollision")
            try:
                c.set_editor_property("use_default_collision", False)
            except Exception:  # noqa: BLE001
                pass
            c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
            c.set_editor_property("can_ever_affect_navigation", False)
            n += 1
    print("scare cards: %d components set to NoCollision" % n)
    return n


FIXES = [fix_scare_cards]


def apply_all():
    out = {}
    with u.ScopedEditorTransaction("Domruine pathing fixes") as _t:
        for f in FIXES:
            out[f.__name__] = f()
    return out


def land():
    """Apply every fix, prove the cards are clean, save the map package once (never Save All, no retry loop)."""
    w = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if w is None or w.get_name() != "SK_Domruine":
        raise RuntimeError("open SK_Domruine first (world: %s)" % (w.get_name() if w else None))
    if u.get_editor_subsystem(u.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError("stop PIE first")
    apply_all()
    bad = 0
    for a in _actors():
        if a.get_actor_label().startswith("DOM_Scare_"):
            for c in a.get_components_by_class(u.StaticMeshComponent):
                if str(c.get_collision_profile_name()) != "NoCollision" or                         c.get_collision_enabled() != u.CollisionEnabled.NO_COLLISION:
                    bad += 1
    if bad:
        raise RuntimeError("%d scare card components still collide" % bad)
    ok = u.EditorLoadingAndSavingUtils.save_packages([w.get_outermost()], True)
    print("SK_Domruine saved: %s" % ok)
    if not ok:
        import glob
        import os
        for tmp in glob.glob("D:/UE5Projects/RTS_Survival/Saved/SK_Domruine*.tmp"):
            os.remove(tmp)                       # a failed save leaves a 33 MB temp copy per try
        raise RuntimeError("save failed: another editor holds SK_Domruine.umap (error 32); close it, retry once")
    return ok
