"""Writes Blueprints as text (components, defaults and graph pins) for reading. PD_DUMP = asset paths, comma separated."""
import os

import unreal

sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
BFL = unreal.SubobjectDataBlueprintFunctionLibrary
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/play/dump/"


def export(target, name):
    """@return Whether the object was written as T3D text; only what differs from the class is in it."""
    task = unreal.AssetExportTask()
    task.object = target
    task.filename = OUT + name
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    task.exporter = unreal.ObjectExporterT3D()
    return unreal.Exporter.run_asset_export_task(task)


def dump_components(asset, name):
    """Writes the component tree and each component's own values."""
    rows, seen, handles = [], set(), sds.k2_gather_subobject_data_for_blueprint(asset)
    for handle in handles:
        data = BFL.get_data(handle)
        part = BFL.get_object_for_blueprint(data, asset)
        if part is None or part.get_path_name() in seen:
            continue
        seen.add(part.get_path_name())
        above = BFL.get_object_for_blueprint(BFL.get_data(BFL.get_parent_handle(data)), asset)
        rows.append("%s | %s | under %s | inherited %s | native %s" % (
            part.get_name(), part.get_class().get_name(), above.get_name() if above else "-",
            BFL.is_inherited_component(data), BFL.is_native_component(data)))
        export(part, "part.tmp")
        rows += ["    " + line.strip()[:500] for line in open(OUT + "part.tmp", encoding="utf-8", errors="replace")
                 if line.strip() and not line.strip().startswith(("Begin Object", "End Object"))]
    open(OUT + name + ".parts.txt", "w", encoding="utf-8").write("\n".join(rows))
    if os.path.exists(OUT + "part.tmp"):
        os.remove(OUT + "part.tmp")


for path in os.environ["PD_DUMP"].split(","):
    asset = unreal.load_asset(path)
    if asset is None:
        print("PDPLAY dump MISSING", path)
        continue
    name = path.split("/")[-1]
    ok = export(asset, name + ".t3d")
    if isinstance(asset, unreal.Blueprint):
        dump_components(asset, name)
        export(unreal.get_default_object(asset.generated_class()), name + ".cdo.t3d")
    parent = unreal.BlueprintEditorLibrary.generated_class(asset) if isinstance(asset, unreal.Blueprint) else None
    print("PDPLAY dump", ok, path, parent)
print("PDPLAY_DONE step=dump errors=0")
