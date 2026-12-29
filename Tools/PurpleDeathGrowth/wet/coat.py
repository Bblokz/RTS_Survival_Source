"""Inside the game: coat.py vehicle <CoatZ above ground> <amount> <dry> [<x> <y> of one tank]  |  coat.py share <share> <height> 0 <x> <y>  |  coat.py walls <x> <y> <radius> <front above ground> <amount> <dry>
Puts the coat on the spawned tanks, or the test wall on every ruin mesh near a place."""
import sys
import unreal as E
HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/"
# also: max=<n> only the n pieces nearest to the place (no instanced ones)  |  skirts=<cm> the skirts at the foot of the walls lose their coat beyond this distance
opt = dict(a.split("=") for a in sys.argv[2:] if "=" in a)
kind, v = sys.argv[1], [float(a) for a in sys.argv[2:] if "=" not in a]
LOOK = "Tests/LookVeins/" if kind.startswith("veins") else "Tests/LookCheap/" if kind.startswith("cheap") else "Materials/" if kind == "liveshare" else "Tests/Look/"      # cheaphouse, cheapheaptrial ... = the second trial
kind = kind[5:] if kind.startswith(("cheap", "veins")) else kind[4:] if kind == "liveshare" else kind
n = 0
if kind in ("vehicle", "share"):
    parent = E.load_asset(HOME + LOOK + "M_PD_VehicleCoat")
    for c in list(E.ObjectIterator(E.MeshComponent)):
        o = c.get_owner()
        if o is None or "PanzerIV" not in o.get_class().get_name() or not c.is_visible() or c.get_world() is None:
            continue
        at = o.get_actor_location()
        if len(v) > 4 and abs(at.x - v[3]) + abs(at.y - v[4]) > 600:
            continue
        m = E.MaterialLibrary.create_dynamic_material_instance(c, parent)
        ground = at.z
        if kind == "share":          # exactly what FPurpleDeathVehicleCoat sets for a share of the clock
            v[1], v[2], v[0] = min(v[0] / 0.6, 1), 0, v[0] * v[1]
            kind = "vehicle"
        for k, x in (("CoatZ", ground + v[0]), ("GroundZ", ground), ("CoatAmount", v[1]), ("Dryness", v[2])):
            m.set_scalar_parameter_value(k, x)
        c.set_overlay_material(m); n += 1
elif kind == "count":
    # which overlay the rubble wears now: the check before and after a measure
    worn = {}
    for c in E.ObjectIterator(E.StaticMeshComponent):
        m = c.get_editor_property("overlay_material") if c.static_mesh and c.get_world() else None
        if m:
            k = m.get_base_material().get_path_name().split("PurpleDeathGrowth/")[-1].split(".")[0]; worn[k] = worn.get(k, 0) + 1
    E.log("PD_SWAP overlays %s" % worn)
elif kind in ("heaplive", "heaptrial"):
    # everything that the game itself dressed with the rubble coat, in the live or in the trial version; the game may dress it again, so call this just before a picture
    parent, names, shared = E.load_asset(HOME + ("Materials/" if kind == "heaplive" else LOOK + "") + "M_PD_RubbleCoat"), {}, None
    pieces = []
    for c in list(E.ObjectIterator(E.StaticMeshComponent)):
        if not c.static_mesh or c.get_world() is None:
            continue
        if c.static_mesh.get_name() == "SM_PD_GroundTile" and isinstance(c.get_material(0), E.MaterialInstanceDynamic):
            old, shared = c.get_material(0), E.MaterialLibrary.create_dynamic_material_instance(c, parent)
            shared.set_texture_parameter_value("Field", old.get_texture_parameter_value("Field"))
            shared.set_vector_parameter_value("FieldMin", old.get_vector_parameter_value("FieldMin"))
            shared.set_scalar_parameter_value("TimeOffset", old.get_scalar_parameter_value("TimeOffset"))
        m = c.get_editor_property("overlay_material")
        if m and m.get_base_material().get_name() == "M_PD_RubbleCoat":
            pieces.append((c, m.get_base_material().get_path_name().split("PurpleDeathGrowth/")[-1].split("/")[0]))
    for c, was in pieces:
        k = "%s(%s)" % (c.static_mesh.get_name().replace("SM_Paris", ""), was); names[k] = names.get(k, 0) + 1
        if shared:
            c.set_overlay_material(shared); n += 1
    E.log("PD_SWAP heaps %s" % " ".join("%s*%d" % a for a in sorted(names.items()))[:700])
elif kind in ("house", "houseoff", "rubble", "rubblelive", "rubbleoff"):
    # house <x> <y> <radius> <weakness 0..1> [dryness] [vein glow]: the walls as the game wraps them  |  houseoff ...: their own materials again
    # rubble <x> <y> <radius>: the overlay on everything that is only rubble, fed by the field of the cover that lies there now
    parent = E.load_asset(HOME + ("Materials/M_PD_RubbleCoat" if kind == "rubblelive" else LOOK + "M_PD_RubbleCoat" if kind == "rubble" else LOOK + "M_PD_CoatTest"))
    names, shared, left = set(), None, int(opt.get("max", 100000))
    if kind in ("rubble", "rubblelive"):
        for c in list(E.ObjectIterator(E.StaticMeshComponent)):
            if c.static_mesh and c.get_world() and c.static_mesh.get_name() == "SM_PD_GroundTile" and isinstance(c.get_material(0), E.MaterialInstanceDynamic):
                old, shared = c.get_material(0), E.MaterialLibrary.create_dynamic_material_instance(c, parent)
                shared.set_texture_parameter_value("Field", old.get_texture_parameter_value("Field"))
                shared.set_vector_parameter_value("FieldMin", old.get_vector_parameter_value("FieldMin"))
                shared.set_scalar_parameter_value("TimeOffset", old.get_scalar_parameter_value("TimeOffset"))
                E.log("PD_SWAP field %s %s offset %.2f" % (old.get_texture_parameter_value("Field"), old.get_vector_parameter_value("FieldMin"), old.get_scalar_parameter_value("TimeOffset")))
    def far(c):
        b = E.SystemLibrary.get_component_bounds(c)[0]
        return (b.x - v[0]) ** 2 + (b.y - v[1]) ** 2
    pieces = [c for c in E.ObjectIterator(E.StaticMeshComponent) if c.static_mesh and c.get_world() is not None]
    for c in sorted(pieces, key=far) if "max" in opt else pieces:
        o = c.get_owner()
        if left < 1 or ("max" in opt and isinstance(c, E.InstancedStaticMeshComponent)):
            continue
        path = c.static_mesh.get_path_name()
        # the same names as FPurpleDeathDevourRubble::GetIsRubble
        rubble = "/SM_BerlinCover_" in path or ("/Environment/Paris/" in path and any("/SM_Paris" + a in path for a in ("Foot_", "Haus_Heap_", "Haus_Debris_", "Fall_Heap_", "_Debris_Stone_", "_Remnant_Stones")))
        if o is None or not c.is_visible() or ("/Paris/Haussmann/" not in path and not rubble):
            continue
        many = isinstance(c, E.InstancedStaticMeshComponent)
        b, e, r = E.SystemLibrary.get_component_bounds(c)
        if not many and (abs(b.x - v[0]) > v[2] or abs(b.y - v[1]) > v[2]):
            continue
        own = [c.static_mesh.get_material(s) for s in range(c.get_num_materials())]
        only_stones = all(m is not None and "Rubble" in m.get_name() for m in own)
        if kind.startswith("rubble"):
            if rubble:
                left -= 1
                if "SM_ParisFoot_" in c.static_mesh.get_name():
                    c.set_editor_property("overlay_material_max_draw_distance", float(opt.get("skirts", 14000)))
                c.set_overlay_material(shared); names.add(c.static_mesh.get_name() + ("*%d" % c.get_instance_count() if many else "")); n += 1
            continue
        if rubble or only_stones or many:
            continue
        left -= 1
        for s in range(len(own)):
            if kind == "houseoff":
                c.set_material(s, None); continue
            m = E.MaterialLibrary.create_dynamic_material_instance(c, parent)
            m.set_scalar_parameter_value("FrontZ", 5000); m.set_scalar_parameter_value("Amount", 1 + v[3]); m.set_scalar_parameter_value("Dryness", v[4] if len(v) > 4 else 0)
            if len(v) > 5:
                m.set_scalar_parameter_value("VeinGlow", v[5])
            c.set_material(s, m)
        n += 1
    E.log("PD_SWAP ruins %s" % " ".join(sorted(names))[:900])
else:
    parent = E.load_asset(HOME + LOOK + "M_PD_CoatTest")
    names = set()
    for c in list(E.ObjectIterator(E.StaticMeshComponent)):
        o = c.get_owner()
        if o is None or not c.static_mesh or c.get_world() is None or o.get_class().get_name().startswith("PurpleDeath"):
            continue
        b, e, r = E.SystemLibrary.get_component_bounds(c)
        if abs(b.x - v[0]) > v[2] or abs(b.y - v[1]) > v[2] or e.z < 250 or r > 4000:
            continue
        m = E.MaterialLibrary.create_dynamic_material_instance(c, parent)
        for k, x in (("FrontZ", v[3]), ("Amount", v[4]), ("Dryness", v[5])):
            m.set_scalar_parameter_value(k, x)
        for s in range(c.get_num_materials()):
            c.set_material(s, m)
        names.add(c.static_mesh.get_name()); n += 1
    E.log("PD_SWAP walls " + " ".join(sorted(names))[:900])
E.log("PD_SWAP coat %s %d" % (" ".join(sys.argv[1:]), n))
