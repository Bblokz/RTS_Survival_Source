"""Read-only survey of the open menu map for the edge dressing (step8_edges.py): writes Saved/MenuBerlin/edge_survey.json.

Holds the vista cameras, the arenas, the landscape and nav bounds, how many tall pieces (instances included) stand in every
50 m cell, every existing sheet, plane and sky actor, and the ground height on a 25 m grid."""
import json

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/MenuBerlin/edge_survey.json"
CELL = 5000.0
SUB = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def xyz(v):
    return [round(v.x, 1), round(v.y, 1), round(v.z, 1)]


data = {"world": WORLD.get_path_name(), "vistas": [], "arenas": [], "special": [], "classes": {}, "bounds": {}}
loading = unreal.EditorLoadingAndSavingUtils
data["dirty_maps"] = [p.get_name() for p in loading.get_dirty_map_packages()]
data["dirty_content"] = [p.get_name() for p in loading.get_dirty_content_packages()]
cells, instanced = {}, {}
for actor in SUB.get_all_level_actors():
    name, label = actor.get_class().get_name(), actor.get_actor_label()
    data["classes"][name] = data["classes"].get(name, 0) + 1
    if name == "RTSMenuBattleVista":
        t = actor.get_actor_transform()
        data["vistas"].append([label] + [xyz(t.transform_location(actor.get_editor_property(k)))
                                         for k in ("m_camera_start", "m_camera_end", "m_look_start", "m_look_end")]
                              + [actor.get_editor_property("m_field_of_view")])
    elif name == "RTSMenuBattleArena":
        data["arenas"].append([label, xyz(actor.get_actor_location())])
    if name in ("Landscape", "NavMeshBoundsVolume", "BlockingVolume"):
        o, e = actor.get_actor_bounds(False)
        data["bounds"][label] = [xyz(o), xyz(e)]
    if any(k in name + label for k in ("Fog", "Sheet_", "SKIRT_", "MenuHorizon", "Sky", "Sun", "PostProcess")):
        if len(data["special"]) < 160:
            data["special"].append([label, name, xyz(actor.get_actor_location()), xyz(actor.get_actor_scale3d())])
        continue
    if name == "Landscape":
        continue
    for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
        mesh = comp.static_mesh
        if mesh is None or not comp.is_visible():
            continue
        height = mesh.get_bounding_box().max.z - mesh.get_bounding_box().min.z
        if isinstance(comp, unreal.InstancedStaticMeshComponent):
            count = comp.get_instance_count()
            key = "%s|%s" % (label, mesh.get_name())
            instanced[key] = [count, round(height)]
            places = [comp.get_instance_transform(i, True) for i in range(count)] if height > 200 else []
        else:
            places = [comp.get_world_transform()]
        for t in places:
            top = height * t.scale3d.z
            if top < 250 or top > 9000:
                continue
            cell = "%d,%d" % (t.translation.x // CELL, t.translation.y // CELL)
            entry = cells.setdefault(cell, [0, 0])
            entry[0] += 1
            entry[1] = max(entry[1], round(top))
data["cells"], data["instanced"] = cells, instanced
ground = []
for ix in range(-26, 27):
    row = []
    for iy in range(-26, 27):
        x, y = ix * 2300.0, iy * 2300.0
        hit = unreal.SystemLibrary.line_trace_single(WORLD, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -5000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                     unreal.DrawDebugTrace.NONE, True)
        row.append(round(hit.to_tuple()[4].z) if hit is not None else None)
    ground.append(row)
data["ground_2300"] = ground
kit = {}
ROOT = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/"
for folder in ("Meshes", "Footprints"):
    for path in unreal.EditorAssetLibrary.list_assets(ROOT + folder, False):
        mesh = unreal.load_asset(path)
        if isinstance(mesh, unreal.StaticMesh):
            box = mesh.get_bounding_box()
            nanite = mesh.get_editor_property("nanite_settings").get_editor_property("enabled")
            kit[mesh.get_name()] = [xyz(box.min), xyz(box.max), mesh.get_num_triangles(0), mesh.get_num_lods(), nanite,
                                    [str(m.material_interface.get_name()) for m in mesh.static_materials
                                     if m.material_interface]]
data["kit"] = kit
with open(OUT, "w") as handle:
    json.dump(data, handle)
print("survey", data["world"], "dirty", data["dirty_maps"], len(data["dirty_content"]))
