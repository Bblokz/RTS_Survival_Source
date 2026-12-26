"""Read only: writes what the placement needs from the real assets and the real map (a private copy of it).
  Saved/Paris/atmo/meshes.json   triangles of every Haussmann ruin and heap, local space, with UV0 (the band of the atlas tells stone, zinc, iron, wood)
  Saved/Paris/atmo/map.json      every actor with label, class, place, size and static meshes
  the pan speeds of the cloud shade of the sun, and what the fire system of the project is made of"""
import json
import os

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/"
HAUS = "/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Meshes"
COPY = "/Game/RTS_Survival/Maps/COOP/TMP_ParisAtmo"


def log(*a):
    unreal.log_warning("PARATMO " + " ".join(str(x) for x in a))


meshes = {}
for path in unreal.EditorAssetLibrary.list_assets(HAUS, False):
    mesh = unreal.load_asset(path)
    if not isinstance(mesh, unreal.StaticMesh):
        continue
    sections = []
    for s in range(mesh.get_num_sections(0)):
        verts, tris, normals, uvs, _t = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, s)
        sections.append(dict(v=[[round(p.x, 1), round(p.y, 1), round(p.z, 1)] for p in verts], t=list(tris),
                             n=[[round(p.x, 2), round(p.y, 2), round(p.z, 2)] for p in normals], uv=[[round(p.x, 4), round(p.y, 4)] for p in uvs]))
    meshes[mesh.get_name()] = sections
json.dump(meshes, open(OUT + "meshes.json", "w"))
log("meshes", len(meshes))

for path in ("/Game/RTS_Survival/Materials/Sky/M_Clouds_Default",):
    mat = unreal.load_asset(path)
    mel = unreal.MaterialEditingLibrary
    log(path, mat.get_class().get_name() if mat else None)
    if isinstance(mat, unreal.MaterialInstance):
        log("scalars", [(str(n), mel.get_material_instance_scalar_parameter_value(mat, n)) for n in mel.get_scalar_parameter_names(mat)],
            "vectors", [(str(n), str(mel.get_material_instance_vector_parameter_value(mat, n))) for n in mel.get_vector_parameter_names(mat)], mat.get_base_material().get_path_name())
        mat = mat.get_base_material()
    if mat:
        def show(e, depth=0):
            if e is None or depth > 14:
                return
            info = {}
            for p in ("speed_x", "speed_y", "parameter_name", "default_value", "r", "g", "const_a", "const_b"):
                try:
                    info[p] = str(e.get_editor_property(p))[:60]
                except Exception:  # noqa: BLE001
                    pass
            log("  " * depth, e.get_class().get_name().replace("MaterialExpression", ""), info)
            for i in mel.get_inputs_for_material_expression(mat, e):
                show(i, depth + 1)
        show(mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR))

if os.path.exists(COPY.replace('/Game/', 'D:/UE5Projects/RTS_Survival/Content/') + '.umap'):
    unreal.EditorLoadingAndSavingUtils.load_map(COPY)
    rows = []
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        p, r, s = a.get_actor_location(), a.get_actor_rotation(), a.get_actor_scale3d()
        origin, extent = a.get_actor_bounds(False)
        parts = []
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.get_editor_property("static_mesh")
            if m:
                w = c.get_world_transform()
                rr = w.rotation.rotator()
                many = c.get_instance_count() if isinstance(c, unreal.InstancedStaticMeshComponent) else 0
                parts.append([m.get_name(), round(w.translation.x, 1), round(w.translation.y, 1), round(w.translation.z, 1), round(rr.roll, 2), round(rr.pitch, 2), round(rr.yaw, 2),
                              round(w.scale3d.x, 3), many, bool(c.is_visible())])
        rows.append(dict(label=a.get_actor_label(), cls=a.get_class().get_name(), at=[round(p.x, 1), round(p.y, 1), round(p.z, 1)], yaw=round(r.yaw, 2), scale=round(s.x, 3),
                         box=[round(v) for v in (origin.x, origin.y, origin.z, extent.x, extent.y, extent.z)], tags=[str(t) for t in a.tags], parts=parts[:12]))
    json.dump(rows, open(OUT + "map.json", "w"))
    log("map actors", len(rows))
log("DONE")
