"""Inside the game, for the cost batch: cost_look.py coats <on|noskirt|off> <x> <y> <radius> [houses=<n nearest>]
Puts the saved coats on the walls and the rubble as the game does (PurpleDeathDevourHouses.cpp Paint: numbers on the mesh; PurpleDeathDevourRubble.cpp: one shared overlay), or takes them off.
Needs a growth that is not dangerous, otherwise the game paints over it. noskirt = all rubble except SM_ParisFoot_*: the most that a shorter distance for the skirts could ever save.
The distance itself cannot be tried: the skirts on the map are hierarchical instances, and the engine knows no overlay distance for those."""
import sys
import unreal as E
HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/"
mode, x, y, radius = sys.argv[2], *map(float, sys.argv[3:6])
most = next((int(a.split("=")[1]) for a in sys.argv if a.startswith("houses=")), 100000)
HEIGHT, AMOUNT, DRY, DIRECTION = 5, 6, 7, 35
on, walls, rubble, coat = mode != "off", [], [], None
for c in list(E.ObjectIterator(E.StaticMeshComponent)):
    o = c.get_owner()
    if o is None or not c.static_mesh or c.get_world() is None:
        continue
    path, many = c.static_mesh.get_path_name(), isinstance(c, E.InstancedStaticMeshComponent)
    if c.static_mesh.get_name() == "SM_PD_GroundTile" and coat is None and isinstance(c.get_material(0), E.MaterialInstanceDynamic):
        old, coat = c.get_material(0), E.MaterialLibrary.create_dynamic_material_instance(c, E.load_asset(HOME + "M_PD_RubbleCoat"))
        coat.set_texture_parameter_value("Field", old.get_texture_parameter_value("Field"))
        coat.set_vector_parameter_value("FieldMin", old.get_vector_parameter_value("FieldMin"))
        coat.set_scalar_parameter_value("TimeOffset", old.get_scalar_parameter_value("TimeOffset"))
    # the same names as FPurpleDeathDevourRubble::GetIsRubble
    if "/SM_BerlinCover_" in path or ("/Environment/Paris/" in path and any("/SM_Paris" + a in path for a in ("Foot_", "Haus_Heap_", "Haus_Debris_", "Fall_Heap_", "_Debris_Stone_", "_Remnant_Stones"))):
        rubble.append(c)
    elif "/Paris/Haussmann/" in path and not many and c.is_visible():
        b, e, r = E.SystemLibrary.get_component_bounds(c)
        if abs(b.x - x) < radius and abs(b.y - y) < radius:
            walls.append(((b.x - x) ** 2 + (b.y - y) ** 2, c.get_path_name(), c))
walls.sort(key=lambda a: a[:2])
for n, (_, _, c) in enumerate(walls):
    wears = on and n < most
    for slot, value in ((DIRECTION, 0.0), (AMOUNT, 2.0 if wears else 0.0), (DRY, 0.0), (HEIGHT, 9000.0 if wears else 0.0)):      # amount 1 + weakness 1: the dearest state
        c.set_custom_primitive_data_float(slot, value)
kinds = {}
for c in rubble:
    skirt = "/SM_ParisFoot_" in c.static_mesh.get_path_name()
    wears = on and coat is not None and not (skirt and mode == "noskirt")
    c.set_overlay_material(coat if wears else None)
    k = "%s %s %s" % ("skirt" if skirt else "other", c.get_class().get_name(), "coat" if wears else "bare"); kinds[k] = kinds.get(k, 0) + 1
E.log("PD_COST coats %s walls %d of %d, field %s, rubble %s" % (mode, min(most, len(walls)) if on else 0, len(walls), coat is not None, sorted(kinds.items())))
