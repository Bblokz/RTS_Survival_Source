import unreal, json, os
P = ["/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/53K_45MM/Mesh/SK_TW_53K",
     "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/120Mortar/Mesh/SK_TW_mortar120",
     "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Meshes/SK_DShKPit_Gun",
     "/Game/SandBagPack/Mesh/SM_SandBag_Single_01", "/Game/SandBagPack/Mesh/SM_SandBag_Single_02",
     "/Game/SandBagPack/Mesh/SM_SandBag_Single_03", "/Game/SandBagPack/Mesh/SM_SandBag_Single_04",
     "/Game/SandBagPack/Mesh/SM_SandBag_Wall_01", "/Game/SandBagPack/Mesh/SM_SandBag_Wall_02", "/Game/SandBagPack/Mesh/SM_SandBag_Wall_03",
     "/Game/SandBagPack/Mesh/SM_SandBag_Corner_01", "/Game/SandBagPack/Mesh/SM_SandBag_Bunker_01"]
out = {}
for p in P:
    m = unreal.load_asset(p)
    if m is None: out[p] = None; continue
    b = m.get_bounds(); o, e = b.origin, b.box_extent
    d = {"min": [round(o.x-e.x,1), round(o.y-e.y,1), round(o.z-e.z,1)], "max": [round(o.x+e.x,1), round(o.y+e.y,1), round(o.z+e.z,1)]}
    try: d["mats"] = [s.material_interface.get_name() if s.material_interface else None for s in m.get_editor_property("static_materials")]
    except Exception:
        d["mats"] = [s.material_interface.get_name() if s.material_interface else None for s in m.get_editor_property("materials")]
    out[p.split("/")[-1]] = d
for a in unreal.EditorAssetLibrary.list_assets("/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/53K_45MM", True, False) + unreal.EditorAssetLibrary.list_assets("/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/120Mortar", True, False) + unreal.EditorAssetLibrary.list_assets("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit", True, False):
    print("WP_ASSET", a)
json.dump(out, open(os.path.join(unreal.Paths.project_saved_dir(), "SkirmishAI/WallPlatform/probe2.json"), "w"), indent=1)
print("WP_PROBE2 done")
