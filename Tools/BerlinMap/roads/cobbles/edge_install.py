"""Live: edge colours on the 92 + 92 road pieces, landscape blend in M_BerlinRoadCobble, narrower on the S_A road."""
import sys, traceback
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Saved/CobbleDepth")
import unreal as ue
import edge_material, edge_meshes as ME
from cobble_material import EDIT as E
LIB = ue.EditorAssetLibrary
try:
    master = ue.load_asset(ME.ROAD + "/M_BerlinRoadCobble")
    names = [str(n) for n in E.get_scalar_parameter_names(master)]
    if "EdgeWidthM" in names: raise RuntimeError("edge blend is already in the master, nothing done")
    save = []
    for tag, d in (("Ger", "Meshes"), ("Coop", "Meshes_Coop")):
        folder = f"D:/UE5Projects/RTS_Survival/Saved/CobbleDepth/edges/{tag}/fbx"; path = f"{ME.ROAD}/{d}"
        import os
        todo = [f[:-4] for f in os.listdir(folder)]
        old = {n: (ME.facts(ue.load_asset(f"{path}/{n}"))[1:], [ue.load_asset(f"{path}/{n}").get_material(i).get_path_name() for i in range(len(ME.slots(ue.load_asset(f"{path}/{n}"))))]) for n in todo}
        new = ME.import_fbx(folder, path)
        s = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
        for n, mesh in new.items():
            for i, slot in enumerate(ME.slots(mesh)): mesh.set_material(i, ue.load_asset(f"{ME.ROAD}/{slot}"))
            now = (ME.facts(mesh)[1:], [mesh.get_material(i).get_path_name() for i in range(len(ME.slots(mesh)))])
            if now != old[n] or not s.has_vertex_colors(mesh): raise RuntimeError(f"{n} changed: {old[n]} {now}")
        save += list(new.values()); print("PBR", tag, len(new), "pieces ready")
    edge_material.add_edge(master)
    side = ue.load_asset(ME.ROAD + "/MI_BerlinRoad_S_A")
    E.set_material_instance_scalar_parameter_value(side, "EdgeWidthM", 0.8)
    E.set_material_instance_scalar_parameter_value(side, "EdgeDust", 0.15)
    E.update_material_instance(side)
    for t in ("D_A", "M_A", "S_A"):
        mi = ue.load_asset(f"{ME.ROAD}/MI_BerlinRoad_{t}"); n = E.get_statistics(mi).num_pixel_shader_instructions
        print("PBR", t, "instructions", n, "cobbles", E.get_material_instance_static_switch_parameter_value(mi, "CobbleOn"))
        if not 520 <= n <= 600: raise RuntimeError("unexpected shader size, nothing saved")
    bad = [a.get_name() for a in save + [master, side] if not LIB.save_loaded_asset(a, False)]
    print("PBR saved", len(save) + 2 - len(bad), "NOT saved", bad)
    print("PBR EDGE INSTALLED" if not bad else "PBR INCOMPLETE")
except Exception:
    print("PBR FAILED\n" + traceback.format_exc())
