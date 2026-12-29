"""Inside the game: logs which material each part of the Purple Death wears now, as the game's own code gave it, and which tanks wear the coat."""
import collections
import unreal as E
seen = collections.Counter()
for c in list(E.ObjectIterator(E.MeshComponent)):
    o = c.get_owner()
    if o is None or c.get_world() is None:
        continue
    if o.get_class().get_name().startswith("PurpleDeath") and isinstance(c, E.StaticMeshComponent) and c.static_mesh:
        for m in c.get_materials():
            p = m
            while isinstance(p, E.MaterialInstanceDynamic):
                p = p.get_editor_property("parent")
            seen["%s: %s%s" % (c.static_mesh.get_name(), p.get_path_name().split(".")[0].split("PurpleDeathGrowth/")[-1] if p else "NONE", "" if c.is_visible() else " (hidden)")] += 1
    elif isinstance(c, (E.StaticMeshComponent, E.SkeletalMeshComponent)):
        m = c.get_editor_property("overlay_material")
        if m and "VehicleCoat" in str(m.get_base_material().get_path_name()):
            seen["coat on %s: %s amount %.2f" % (o.get_class().get_name(), m.get_base_material().get_path_name().split("PurpleDeathGrowth/")[-1].split(".")[0], m.get_scalar_parameter_value("CoatAmount"))] += 1
for k in sorted(seen):
    E.log("PD_WEARS %s x%d" % (k, seen[k]))
E.log("PD_WEARS total %d" % sum(seen.values()))
