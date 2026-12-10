"""Headless probe for the Domruine ambient setups (searchlight, pew fire, roof drip): meshes, materials, params."""
import json

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/ambient/probe.txt"
lines = []


def log(*a):
    lines.append(" ".join(str(x) for x in a))


def mesh_info(path):
    m = unreal.load_asset(path)
    if m is None:
        log("MISSING", path)
        return
    b = m.get_bounding_box()
    mats = [str(s.material_interface.get_path_name()) if s.material_interface else None for s in m.static_materials]
    log("MESH", path, "min", b.min, "max", b.max, "mats", mats)


def mi_params(path):
    mi = unreal.load_asset(path)
    if mi is None:
        log("MISSING", path)
        return
    log("MAT", path, type(mi).__name__)
    try:
        log("  parent", mi.get_editor_property("parent").get_path_name())
    except Exception:
        pass
    mel = unreal.MaterialEditingLibrary
    for fn, kind in ((mel.get_scalar_parameter_names, "scalar"), (mel.get_vector_parameter_names, "vector"),
                     (mel.get_texture_parameter_names, "texture")):
        try:
            log("  ", kind, [str(n) for n in fn(mi)])
        except Exception as e:
            log("  ", kind, "err", e)
    try:
        base = mi
        while isinstance(base, unreal.MaterialInstance):
            base = base.get_editor_property("parent")
        log("  base", base.get_path_name(), "domain", base.get_editor_property("material_domain"),
            "blend", base.get_editor_property("blend_mode"))
    except Exception as e:
        log("  base err", e)


for p in ("/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/SM_Dom_Bank_A",
          "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/SM_Dom_Bank_B",
          "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/SM_Dom_Arch_A",
          "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/SM_Dom_Arch_B",
          "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/R5/SM_Dom_RoofVault_A",
          "/Engine/BasicShapes/Cone", "/Engine/BasicShapes/Cylinder", "/Engine/BasicShapes/Plane"):
    mesh_info(p)
for p in ("/Game/Crater_Decals/Decals/Scorched_Embers/MI_Decal_Crater_Embers_Scattered_01",
          "/Game/Crater_Decals/Decals/Scorched_Embers/MI_Decal_Crater_Embers_01",
          "/Game/NordicHarbour/Materials/Puddles/M_Puddle_Inst",
          "/Game/MillitaryBase/Landscape/Materials/MI_WetnessDecal_Inst",
          "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/MI_LF_BerlinAtmo_Flame_0"):
    mi_params(p)
for p in ("/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_BusFire",
          "/Game/RTS_Survival/Sounds/Explosions/Grenades/LargeGrenade/explosion_far_distant_08",
          "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Megaphone/Sound/S_SirenLoop"):
    s = unreal.load_asset(p)
    if s is None:
        log("MISSING", p)
        continue
    log("SOUND", p, "dur", s.get_editor_property("duration"), "loop", s.get_editor_property("looping"),
        "att", s.get_editor_property("attenuation_settings"), "class", s.get_editor_property("sound_class_object"))
    try:
        ai = s.get_editor_property("asset_import_data")
        log("  src", [f.get_editor_property("relative_filename") for f in ai.get_editor_property("source_data").get_editor_property("source_files")])
    except Exception as e:
        log("  src err", e)
# find the arch / roof-vault mesh paths in the dress (R5 kit folder may differ)
reg = unreal.AssetRegistryHelpers.get_asset_registry()
for name in ("SM_Dom_RoofVault_A", "SM_Dom_RoofVault_B", "T_Puddlemap1"):
    for a in reg.get_assets_by_package_name if False else []:
        pass
flt = unreal.ARFilter(package_paths=["/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom"], recursive_paths=True)
for a in reg.get_assets(flt):
    n = str(a.asset_name)
    if "Vault" in n or "Arch" in n:
        log("ASSET", a.package_name)
with open(OUT, "w", encoding="utf-8") as h:
    h.write("\n".join(lines))
