"""Read only: every slot of the round 6 meshes in the live folder against the material that is meant, also per LOD section and on the Blueprints' components."""
import json
import traceback

import unreal as u

D = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Death"
RECORD = json.load(open("V:/RR_Velbert/death/maps/sites.json"))
bad, say = [], lambda t: u.log("VELDTH " + t)


def meant(asset, slot):
    return "M_VEL_DTH_Magnesium" if "Embers" in asset else "MI_VEL_DTH_" + slot


def run():
    sub = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    want = {}
    for asset, info in RECORD.items():
        if asset == "story":
            continue
        mesh = u.load_asset("%s/Meshes/%s" % (D, asset))
        have = [(str(m.material_slot_name), m.material_interface.get_name() if m.material_interface else None) for m in mesh.static_materials]
        want[asset] = [meant(asset, "SoilOld" if "S0_Soil" in asset else s) for s in info["slots"]]
        sections = [[sub.get_lod_material_slot(mesh, lod, s) for s in range(mesh.get_num_sections(lod))] for lod in range(sub.get_lod_count(mesh))]
        ok = [h[1] for h in have] == want[asset] and all(sorted(x) == list(range(len(want[asset]))) for x in sections)
        if not ok:
            bad.append(asset)
        say("%s %s slots %s meant %s sections per lod %s" % ("ok " if ok else "BAD", asset, have, want[asset], sections))
    for name, skin in dict(Canister="Hard", CanisterTorn="Hard", Basket="Hard", BasketFallen="Hard", Sign="Hard", Embers="", Briar_A="Briar", Briar_B="Briar", Briar_C="Briar", Knot="Knot", EarthRim="Earth").items():
        mesh = u.load_asset("%s/Meshes/SM_VEL_DTH_%s" % (D, name))
        want["SM_VEL_DTH_" + name] = [meant(name, skin)]
        have = [m.material_interface.get_name() if m.material_interface else None for m in mesh.static_materials]
        ok = have == want["SM_VEL_DTH_" + name]
        if not ok:
            bad.append(name)
        say("%s %s shows %s" % ("ok " if ok else "BAD", name, have))
    reader, lib = u.get_engine_subsystem(u.SubobjectDataSubsystem), u.SubobjectDataBlueprintFunctionLibrary
    for name in ("BP_VEL_DemeterSite_Wagon", "BP_VEL_DemeterSite_Orchard", "BP_VEL_DemeterSite_Shelter", "BP_VEL_DTH_S1_Wagon", "BP_VEL_DTH_S2_Tree_A", "BP_VEL_DTH_S2_Tree_B", "BP_VEL_DTH_S2_Tree_C", "BP_VEL_DTH_DeadCanister_Bare"):
        bp = u.load_asset(D + "/" + name)
        for h in reader.k2_gather_subobject_data_for_blueprint(bp):
            c = lib.get_object_for_blueprint(lib.get_data(h), bp)
            if isinstance(c, u.StaticMeshComponent) and c.static_mesh:
                m = c.static_mesh.get_name()
                shown = [x.get_name() if x else None for x in c.get_materials()]
                ok = m not in want or shown == want[m]
                if not ok:
                    bad.append(name + "." + c.get_name())
                say("%s %s.%s %s shows %s%s" % ("ok " if ok else "BAD", name, c.get_name(), m, shown, "" if m in want else " (older mesh, not compared)"))
    for skin in ("Soil", "SoilOld", "Story", "DeadWood"):
        m = u.load_asset("%s/Materials/MI_VEL_DTH_%s" % (D, skin))
        for k, t in (("BaseColor", "BC"), ("Normal", "N"), ("ORM", "ORM")):
            x = u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(m, k)
            ok = x and x.get_name() == "T_VEL_DTH_%s_%s" % (skin, t)
            if not ok:
                bad.append(skin + t)
            say("%s MI %s.%s = %s" % ("ok " if ok else "BAD", skin, k, x.get_name() if x else None))
    say("SLOTS DONE bad=%d %s" % (len(bad), bad))


try:
    run()
except Exception:  # noqa: BLE001
    u.log_warning("VELDTH FAIL " + traceback.format_exc())
