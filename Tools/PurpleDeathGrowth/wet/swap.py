"""Runs inside the game (script line: exec py <this file> wet|live|old). Puts the wet or the old materials on what stands on the map now,
so both looks can be photographed and measured in one run."""
import sys
import unreal as E

HOME = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/"
WET = sys.argv[1] != "old"          # wet = the trial in Tests/Look, live = the wet materials the game uses, old = Warsaw's
NEW = {"wet": "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Look/", "cheap": "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/LookCheap/", "veins": "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/LookVeins/"}.get(sys.argv[1])
PARTS = sys.argv[2:] or ["ground", "detail", "body"]          # swap only these
ORG = [("TEXTURE", ("NormalMap", "MaskMap")), ("SCALAR", ("PoseFrame", "Morph", "Wither", "GrowIn", "GlowStrength", "SwellAmount", "SwellRate", "PulseLength", "TipDelay")), ("VECTOR", ("PulseOrigin", "GrowSink"))]
count = {"ground": 0, "detail": 0, "body": 0}


def carry(old, new, names, kind):
    for n in names:
        v = getattr(old, "get_%s_parameter_value" % kind.lower())(n)
        if v is not None:
            getattr(new, "set_%s_parameter_value" % kind.lower())(n, v)


for c in list(E.ObjectIterator(E.StaticMeshComponent)):
    owner = c.get_owner()
    if owner is None or not c.static_mesh or c.get_world() is None or not owner.get_class().get_name().startswith("PurpleDeath"):
        continue
    mesh = c.static_mesh.get_name()
    if owner.get_class().get_name() == "PurpleDeathGround":
        base = "M_PD_Ground" if mesh == "SM_PD_GroundTile" else "M_PD_Detail"
        if ("ground" if base.endswith("Ground") else "detail") not in PARTS:
            continue
        parent = E.load_asset((NEW or HOME) + base + ("Wet" if WET else ""))
        old = c.get_material(0)
        if parent is None:
            E.log("PD_SWAP missing " + base); continue
        new = E.MaterialLibrary.create_dynamic_material_instance(c, parent)
        carry(old, new, ("Field",), "TEXTURE"); carry(old, new, ("FieldMin",), "VECTOR"); carry(old, new, ("TimeOffset",), "SCALAR")
        for slot in range(c.get_num_materials()):
            c.set_material(slot, new)
        count["ground" if base.endswith("Ground") else "detail"] += 1
    elif mesh.startswith("SM_PD_") and "body" in PARTS:
        name = mesh[6:]
        for slot in range(c.get_num_materials()):
            old = c.get_material(slot)
            dynamic = isinstance(old, E.MaterialInstanceDynamic)
            parent = E.load_asset((NEW or HOME + "Organisms/") + "MI_PD_" + name + ("Wet" if WET else ""))
            if parent is None:
                E.log("PD_SWAP no material for " + name); continue
            new = E.MaterialLibrary.create_dynamic_material_instance(c, parent)
            for kind, names in ORG if dynamic else ():
                carry(old, new, names, kind)
            c.set_material(slot, new)
            count["body"] += 1
E.log("PD_SWAP %s %s" % (sys.argv[1], count))
