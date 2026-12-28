"""Read only: the materials in the track slots of all vehicles, their parameters, and their colour textures as png."""
import json
import unreal

ROOT = "D:/UE5Projects/RTS_Survival/Saved/TrackFleet/"
ME = unreal.MaterialEditingLibrary
data = json.load(open(ROOT + "inventory.json"))
refs = json.load(open(ROOT + "refs.json"))
used = {}
for vehicle, v in data["vehicles"].items():
    for c in v["components"]:
        m = c.get("mesh")
        if m in refs:
            slots = data["meshes"][m]["slots"]
            for i, (slot, default) in enumerate(slots):
                override = c["materials"][i] if i < len(c["materials"]) else None
                used.setdefault(override or default, set()).add("%s:%d" % (m.split("/")[-1], i))
out, textures = {}, {}
for path in sorted(p for p in used if p):
    material = unreal.load_asset(path)
    base = material.get_base_material()
    row = {"base": base.get_path_name().split(".")[0], "used": sorted(used[path]), "scalars": {}, "textures": {}, "skeletal": base.get_editor_property("used_with_skeletal_mesh")}
    if isinstance(material, unreal.MaterialInstanceConstant):
        for n in ME.get_scalar_parameter_names(base):
            row["scalars"][str(n)] = round(ME.get_material_instance_scalar_parameter_value(material, n), 3)
        for n in ME.get_texture_parameter_names(base):
            t = ME.get_material_instance_texture_parameter_value(material, n)
            row["textures"][str(n)] = t.get_path_name().split(".")[0] if t else None
    else:
        for t in ME.get_used_textures(material) if hasattr(ME, "get_used_textures") else []:
            row["textures"][t.get_name()] = t.get_path_name().split(".")[0]
        row["scalars"] = {str(n): round(ME.get_material_default_scalar_parameter_value(material, n), 3) for n in ME.get_scalar_parameter_names(material)}
    for t in row["textures"].values():
        if t:
            textures[t] = 1
    out[path] = row
json.dump(out, open(ROOT + "materials.json", "w"), indent=1)
done = 0
print("ZZ materials", len(out))
for p, r in out.items():
    print("ZZ", p.split("/")[-1], "|", r["base"].split("/")[-1], r["skeletal"], r["scalars"], {k: (v or "-").split("/")[-1] for k, v in r["textures"].items()}, r["used"])
for t in sorted(textures):
    asset = unreal.load_asset(t)
    if not isinstance(asset, unreal.Texture2D) or t.startswith("/Engine") or asset.get_editor_property("compression_settings") in (unreal.TextureCompressionSettings.TC_HDR, unreal.TextureCompressionSettings.TC_HDR_COMPRESSED, unreal.TextureCompressionSettings.TC_HALF_FLOAT):
        continue
    if not any(k in t for k in ("rack", "heel")):
        continue
    print("ZZ write", t)
    task = unreal.AssetExportTask()
    task.set_editor_property("object", asset)
    task.set_editor_property("filename", ROOT + "textures/" + t.split("/")[-1] + ".png")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_identical", True)
    task.set_editor_property("prompt", False)
    task.set_editor_property("exporter", unreal.TextureExporterPNG())
    done += 1 if unreal.Exporter.run_asset_export_task(task) else 0
print("ZZ materials", len(out), "textures", len(textures), "written", done)
for p, r in out.items():
    print("ZZ", p.split("/")[-1], "|", r["base"].split("/")[-1], r["skeletal"], r["scalars"], {k: (v or "-").split("/")[-1] for k, v in r["textures"].items()}, r["used"])
