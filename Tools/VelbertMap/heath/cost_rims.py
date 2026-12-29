"""In the running game, as a variant of the cost run: `py cost_rims.py all|oldrims|noplants`.
oldrims: every round 6 wall piece and its fringe shows its round 3 mesh (no turf cap, no edge slabs), so all - oldrims = what the new rims cost.
noplants: heath's plants (single, patches and foliage) hidden; an upper limit, because the map had plants before. `all` puts everything back. Nothing is saved.
Caps and slabs are slots of the wall mesh, therefore they cannot simply be hidden."""
import sys
import traceback

import unreal as u

S = sys.modules.setdefault("vel_cost_rims", type(sys)("vel_cost_rims"))
HOME = "/Velbert/Heath/"
PLANTS = ("Veg_", "Heath_", "Straw_", "Fern_", "Heather", "Tussock", "Bracken")


def main(mode, world=None):
    if getattr(S, "rims", None) is None:
        world = world or next(p for p in u.ObjectIterator(u.PlayerController) if p.get_world() and not p.get_name().startswith("Default__")).get_world()
        S.rims, S.plants, S.old, S.now = [], [], {}, "all"
        for c in u.ObjectIterator(u.StaticMeshComponent):
            if c.get_name().startswith("Default__") or c.get_world() != world:
                continue
            m = c.get_editor_property("static_mesh")
            if not m or HOME not in m.get_path_name() or not c.is_visible():
                continue
            n = m.get_name()
            if ("_Wall_" in n or "_Fringe_" in n) and n.endswith(("_n6", "_r6")):
                if n not in S.old:
                    S.old[n] = u.load_asset(m.get_path_name().replace(n, n[:-3]))
                S.rims.append((c, m, S.old[n]))
            elif any(p in n for p in PLANTS):
                S.plants.append(c)
    done = 0
    if (mode == "oldrims") != (S.now == "oldrims"):
        for c, new, old in S.rims:
            if old and u.SystemLibrary.is_valid(c):
                c.set_mobility(u.ComponentMobility.MOVABLE)       # a static component refuses another mesh
                c.set_static_mesh(old if mode == "oldrims" else new)
                c.set_mobility(u.ComponentMobility.STATIC)
                done += 1
    for c in S.plants:
        try:
            if u.SystemLibrary.is_valid(c):
                c.set_visibility(mode != "noplants")
        except TypeError:                                          # crushed and collected
            pass
    S.now = mode
    shown = sum(1 for c, new, old in S.rims if old and c.get_editor_property("static_mesh") == old)
    told = "VELBERT_ cost rims %s: %d of %d rim components changed, %d show the old mesh, %d kinds without an old mesh; %d plant components %s" % (
        mode, done, len(S.rims), shown, sum(v is None for v in S.old.values()), len(S.plants), "hidden" if mode == "noplants" else "shown")
    u.log(told)
    return told


if __name__ == "__main__" and len(sys.argv) > 1:
    try:
        main(sys.argv[1])
    except Exception:  # noqa: BLE001
        u.log("VELBERT_ cost rims ERROR " + traceback.format_exc())
