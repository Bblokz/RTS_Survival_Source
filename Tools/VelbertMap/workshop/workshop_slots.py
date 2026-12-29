"""Do the live meshes carry the materials they should? Unreal keeps old slot names when a mesh is imported again. Every FBX is imported once more into an empty folder in memory (nothing is saved) and compared
slot by slot: name, triangles, material; then the parts of the live Blueprints, overrides and shell-hole materials.
    WS_NULLRHI=-nullrhi sh ue.sh slots workshop_slots.py"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import workshop_build as W  # noqa: E402  (helpers only: main runs behind __name__)

SMS, FRESH = W.SMS, "/Game/RTS_Survival/Blueprints/Environment/Velbert/WorkshopTrial/TMP_Slots"
faults = []


def say(text):
    unreal.log("WSP " + str(text))


def parts(mesh):
    """(slot name, triangles) of every section, in the order of the sections."""
    names, out = W.slots_of(mesh), []
    for s in range(mesh.get_num_sections(0)):
        i = SMS.get_lod_material_slot(mesh, 0, s)
        tris = len(unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, s)[1]) // 3
        out.append((names[i], tris, i))
    return out


def path(m):
    return m.get_path_name().split(".")[0] if m else None


kit = [n for n in W.kit() if n != "SM_VEL_MillWheel"]
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
live_home, W.MESHES = W.MESHES, FRESH
for n in kit:
    W.import_mesh(n)
W.MESHES = live_home
for n in kit:
    live, fresh = unreal.load_asset(live_home + "/" + n), unreal.load_asset(FRESH + "/" + n)
    if live is None or fresh is None:
        faults.append("%s: live %s fresh %s" % (n, live, fresh))
        continue
    a, b = {}, {}
    for d, m in ((a, live), (b, fresh)):
        for name, tris, _i in parts(m):
            d[name] = d.get(name, 0) + tris
    if a != b:
        faults.append("%s: triangles live %s, file %s" % (n, a, b))
    for s in live.get_editor_property("static_materials"):
        slot, m = str(s.get_editor_property("material_slot_name")), path(s.material_interface)
        if m != W.slot_material(slot) or slot not in b:
            faults.append("%s: slot %s wears %s%s" % (n, slot, m, "" if slot in b else ", not in the file"))
say("%d meshes compared" % len(kit))
for bp in ("Mill_1", "Mill_2", "Mill_3", "Chimney", "GoodsShed"):
    cdo = unreal.get_default_object(unreal.load_asset(W.HOME + "/BP_VEL_" + bp).generated_class())
    for part in ("StaticMesh", "LitMesh", "DarkMesh", "RuinMesh"):
        c = cdo.get_editor_property(part)
        over = [path(m) for m in c.get_editor_property("override_materials") if m]
        if over:
            faults.append("%s.%s has its own materials %s" % (bp, part, over))
    import ruin_blueprints_build as rb
    hole = rb._named(unreal.load_asset(W.HOME + "/BP_VEL_" + bp))["P_WallHoleDamage"][1]
    want = [None if s == "M_VEL_Glow" else W.slot_material(s) + "_WallHoles" for s in W.slots_of(cdo.get_editor_property("StaticMesh").get_editor_property("static_mesh"))]
    have = [path(m) for m in hole.get_editor_property("DamagedMaterials")]
    if want != have:
        faults.append("%s: shell-hole materials %s, should be %s" % (bp, have, want))
for f in faults:
    say("FAULT " + f)
say("RESULT %s slots, %d faults" % ("OK" if not faults else "FAIL", len(faults)))
