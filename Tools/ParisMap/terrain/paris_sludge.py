"""The river bed's sludge without the motif that came back on every tile (black wet blobs).  Outside the editor: writes texsrc/T_Paris_Sludge_D.png from the
Seine package's picture (read only), and T_Paris_Sludge8_D.png for round 8: wet mud (roughness 0.6) between dry plates (0.86) shone like melting snow
towards the sun, so the wet part is nearly as matt as the plates.  As a commandlet: imports them and makes MI_Paris_Sludge, a copy of MI_PSeine_Sludge; step_sludge() in paris_dress_place.py puts it on."""
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/texsrc/"
SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisSeine/Textures/"
try:
    import unreal
except ImportError:
    unreal = None

if unreal is None:
    import numpy as np
    from PIL import Image
    from scipy import ndimage
    a = np.asarray(Image.open(SRC + "T_PSeine_Sludge_D.png")).astype(float) / 255.0
    rgb, rough = a[..., :3] ** 2.2, a[..., 3]
    blur = lambda v, s: np.dstack([ndimage.gaussian_filter(v[..., k], s, mode="wrap") for k in range(v.shape[2])])
    luma = rgb.mean(axis=2)
    blob = ndimage.gaussian_filter((ndimage.gaussian_filter(luma, 3, mode="wrap") < 0.45 * np.median(luma)).astype(float), 5, mode="wrap")
    blob = np.clip(ndimage.gaussian_filter(blob, 6, mode="wrap") * 2.2, 0.0, 1.0)[..., None]
    other = np.roll(np.rot90(rgb), (700, 300), (0, 1))                                       # another part of the same mud fills the holes
    rgb = rgb * (1 - blob) + np.maximum(other, 0.7 * np.median(rgb, axis=(0, 1))) * blob
    low = blur(rgb, 90)
    rgb = rgb * (np.median(low, axis=(0, 1)) / low) ** 0.7                                   # large light and dark patches 70 % flatter
    rough = rough * (1 - blob[..., 0]) + np.maximum(rough, np.median(rough)) * blob[..., 0]
    Image.fromarray((np.clip(np.dstack([np.clip(rgb, 0, 1) ** (1 / 2.2), rough]), 0, 1) * 255 + 0.5).astype(np.uint8)).save(OUT + "T_Paris_Sludge_D.png")
    matt = 0.87 - 0.35 * (0.87 - np.minimum(rough, 0.87))
    Image.fromarray((np.clip(np.dstack([np.clip(rgb, 0, 1) ** (1 / 2.2), matt]), 0, 1) * 255 + 0.5).astype(np.uint8)).save(OUT + "T_Paris_Sludge8_D.png")
    print("mean", rgb.mean(axis=(0, 1)), "was", (a[..., :3] ** 2.2).mean(axis=(0, 1)))
else:
    lib = unreal.EditorAssetLibrary
    HOME, SEINE = "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain", "/Game/RTS_Survival/Blueprints/Environment/Paris/Seine/"
    for name in ("T_Paris_Sludge", "T_Paris_Sludge8"):
        if lib.does_asset_exist(HOME + "/Textures/" + name + "_D"):
            continue                                                                         # a saved map uses it: never import over it
        t = unreal.AssetImportTask()
        for k, v in dict(filename=OUT + name + "_D.png", destination_path=HOME + "/Textures", destination_name=name + "_D", automated=True, replace_existing=True, save=False).items():
            t.set_editor_property(k, v)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        tex, old = unreal.load_asset(HOME + "/Textures/" + name + "_D"), unreal.load_asset(SEINE + "Textures/T_PSeine_Sludge_D")
        for k in ("srgb", "compression_settings", "lod_group", "compression_no_alpha"):
            tex.set_editor_property(k, old.get_editor_property(k))
        path = HOME + "/MI" + name[1:]
        mi = unreal.load_asset(path) if lib.does_asset_exist(path) else lib.duplicate_asset(SEINE + "Materials/MI_PSeine_Sludge", path)
        unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi, "BaseTex", tex)
        unreal.MaterialEditingLibrary.update_material_instance(mi)
        unreal.log_warning("PARIS_SLUDGE saved %s %s size %d" % (lib.save_loaded_asset(tex, False), lib.save_loaded_asset(mi, False), tex.blueprint_get_size_x()))
