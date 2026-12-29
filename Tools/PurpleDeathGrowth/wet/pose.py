"""Inside the game, after swap.py: pose.py <part of mesh name> <parameter>=<value> ... sets numbers on the bodies that stand now."""
import sys
import unreal as E
n = 0
for c in list(E.ObjectIterator(E.StaticMeshComponent)):
    o = c.get_owner()
    if o is None or not c.static_mesh or c.get_world() is None or not o.get_class().get_name().startswith("PurpleDeath") or sys.argv[1] not in c.static_mesh.get_name():
        continue
    for m in c.get_materials():
        if isinstance(m, E.MaterialInstanceDynamic):
            for a in sys.argv[2:]:
                k, v = a.split("="); m.set_scalar_parameter_value(k, float(v)); n += 1
E.log("PD_SWAP pose %s %d" % (" ".join(sys.argv[1:]), n))
