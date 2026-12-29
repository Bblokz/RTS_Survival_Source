"""Read-only: writes down every actor of a Berlin map with all its properties, to compare a map before and after a save.
Commandlet: -run=pythonscript "-script=<this file> <folder>"; compare two folders with sc_census_compare.py (plain python)."""
import json
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/soundscape")
import sc_links

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)


def numbers(*parts):
    return [round(v, 3) for p in parts for v in p.to_tuple()]


def component(c):
    row = [c.get_name(), c.get_class().get_name()]
    if isinstance(c, unreal.SceneComponent):
        row.append(numbers(c.get_editor_property("relative_location"), c.get_editor_property("relative_rotation"), c.get_editor_property("relative_scale3d")))
    if isinstance(c, unreal.StaticMeshComponent):
        mesh = c.get_editor_property("static_mesh")
        row += [mesh.get_path_name() if mesh else None, [m.get_path_name() if m else None for m in c.get_materials()]]
    if isinstance(c, unreal.InstancedStaticMeshComponent):
        row.append(c.get_instance_count())
    return row


def actor(a):
    parent = a.get_attach_parent_actor()
    return {"label": a.get_actor_label(), "class": a.get_class().get_path_name(), "folder": str(a.get_folder_path()),
            "at": numbers(a.get_actor_location(), a.get_actor_rotation(), a.get_actor_scale3d()), "tags": [str(t) for t in a.tags],
            "parent": parent.get_name() if parent else None, "parts": sorted((component(c) for c in a.get_components_by_class(unreal.ActorComponent)), key=lambda r: r[0])}


def census(package):
    name = package.split("/")[-1]
    world = unreal.EditorLoadingAndSavingUtils.load_map(package)
    if world is None or world.get_path_name().split(".")[0] != package:
        unreal.log_error("SND_CENSUS did not open " + package)
        return
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
    with open("%s/%s.json" % (OUT, name), "w", encoding="utf-8") as f:
        json.dump({a.get_path_name(): actor(a) for a in actors}, f, indent=0, sort_keys=True)
    for a in actors:
        if isinstance(a, unreal.LandscapeProxy):
            flags = {p: a.get_editor_property(p) for p in ("enable_nanite", "bake_material_position_offset_into_collision")}
            unreal.log("SND_CENSUS landscape %s %s" % (a.get_actor_label(), flags))
    task = unreal.AssetExportTask()
    for k, v in dict(object=world, exporter=unreal.LevelExporterT3D(), filename="%s/%s.t3d" % (OUT, name), automated=True, prompt=False, replace_identical=True, selected=False).items():
        task.set_editor_property(k, v)
    unreal.log("SND_CENSUS %s: %d actors, text %s, link problems %s" % (name, len(actors), unreal.Exporter.run_asset_export_task(task), sc_links.problems(actors)))


for package in sc_links.MAPS:
    census(package)
