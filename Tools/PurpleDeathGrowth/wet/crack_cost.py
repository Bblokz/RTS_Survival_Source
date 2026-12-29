"""Inside the game, for the quiet batch: a field of broken ground (SM_PD_Bulge_L, held at frame 40 = brightest), far more than an attack makes. An attack ("spine 1 x y") must have been
played before: it makes the game's own slab component, and the field is added to that one.
crack_cost.py make <x> <y> <n>  n x n slabs, 5 m apart | light = the saved material | plain = its master with the switch off: the shader the slab had before"""
import sys
import unreal as E
ORG = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/"
c = next(c for c in E.ObjectIterator(E.InstancedStaticMeshComponent) if c.get_owner() and c.get_owner().get_class().get_name() == "PurpleDeathSpineView" and c.static_mesh and c.static_mesh.get_name() == "SM_PD_Bulge_L")
if sys.argv[1] == "make":
    x, y, n = float(sys.argv[2]), float(sys.argv[3]), int(sys.argv[4])
    hit = E.SystemLibrary.line_trace_single(c, E.Vector(x, y, 3000), E.Vector(x, y, -3000), E.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], E.DrawDebugTrace.NONE, True)
    z = hit.to_tuple()[4].z + 20 if hit else 20
    for k in range(n * n):
        i = c.add_instance(E.Transform(E.Vector(x + (k % n - n / 2) * 500, y + (k // n - n / 2) * 500, z), E.Rotator(yaw=k * 77 % 360), E.Vector(1, 1, 1)), True)
        c.set_custom_data_value(i, 0, 40.0, True); c.set_custom_data_value(i, 1, 0.0, True)
    E.log("PD_SWAP crack_cost %d instances, field at z %.0f" % (c.get_instance_count(), z))
else:
    c.set_material(0, E.load_asset(ORG + "M_PD_Spine") if sys.argv[1] == "plain" else None)
    E.log("PD_SWAP crack_cost %s: %s, %d instances" % (sys.argv[1], c.get_material(0).get_name(), c.get_instance_count()))
