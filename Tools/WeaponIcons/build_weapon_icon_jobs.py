"""Builds Saved/WeaponIcons/jobs.json: one render job per EWeaponName that has no own weapon UI icon (no row in
WeaponUI_Data, or a row on SB_DEFAULT / None).

Inputs (written by the dump / index steps, see Docs/UI/WeaponUIIcons.md):
- Saved/WeaponIcons/weapon_ui_table.json  rows of WeaponUI_Data
- Saved/WeaponIcons/weapon_usage.json     which Blueprints name each weapon (FName pins), from the content scan
Picks the Blueprint that fires the weapon (infantry weapon > turret > team weapon > aircraft > vehicle); OVERRIDES
covers weapons whose user is a building, code, or nothing yet (stand-ins are noted).
    python build_weapon_icon_jobs.py
"""
import json
import os
from pathlib import Path

ROOT = Path("D:/UE5Projects/RTS_Survival/Saved/WeaponIcons")
GAME = "/Game/RTS_Survival/"
BP = GAME + "Blueprints/"

# weapon -> (asset, kind, note). kind "infantry" = hand weapon on the dark background.
OVERRIDES = {
    "MG_15": (BP + "Aircraft/GerAircraft/BF109/Ger_Aircraft_BF109", "vehicle", ""),
    "MG_151": (BP + "Aircraft/GerAircraft/FW_Recon/Ger_Aircraft_FW189_Recon", "vehicle", ""),
    "BK_5_50MM": (BP + "Aircraft/GerAircraft/ME410/Ger_Aircraft_ME4", "vehicle", ""),
    "Bomb_500Gr": (BP + "Aircraft/GerAircraft/BombMeshes/SM_Bomb_500", "vehicle", ""),
    "Bomb_250Gr": (BP + "Aircraft/GerAircraft/BombMeshes/SM_Bomb_250", "vehicle", ""),
    "Bomb_400Gr": (BP + "Aircraft/GerAircraft/BombMeshes/SM_Bomb_400", "vehicle", ""),
    "Mosin": (BP + "Squads/InfantryWeapons/Russian/Mosin/SM_InfWeapon_Mosin", "infantry", ""),
    "Mosin_Snip": (BP + "Squads/InfantryWeapons/Russian/Mosin/Rus_Weapon_MosinSniper", "infantry", ""),
    "SKS": (BP + "Squads/InfantryWeapons/Russian/Sks/SM_InfWeapon_Sks", "infantry", ""),
    "PPS_43_7_62MM": (BP + "Squads/InfantryWeapons/Russian/PPSH43/SM_InfWeapon_PSS43", "infantry", ""),
    "DP_28_7_62MM": (BP + "Squads/InfantryWeapons/Russian/DS39/SM_Rus_InfWeapon_DS39", "infantry",
                     "stand-in: no DP-28 mesh, DS-39 shown"),
    "Fedrov_Avtomat": (BP + "Squads/InfantryWeapons/Russian/Fedrov/SM_Rus_InfWeapon_Fedrov_Avotmat", "infantry", ""),
    "RailGunY": (BP + "Squads/InfantryWeapons/German/YellowRailGun/SM_InfWeapon_RailgunAdvanced", "infantry", ""),
    "DShk_12_7MM": (BP + "Buildings/BuildingExpansions/RusDShKPit/Meshes/SK_DShKPit_Gun", "vehicle", ""),
    "NS_37MM": (BP + "Aircraft/RusAircraft/Ivanov/Mesh/SM_Su2_NS37Pod_Frame", "vehicle",
                "NS-37 gun pod mesh (the bunkers mount the same gun)"),
    "shVAK_20MM": (BP + "Aircraft/RusAircraft/Yastreb/Mesh/SM_Yak3_Frame", "vehicle",
                   "the Yak-3, which mounts the same ShVAK (the KV-5 Blueprint does not spawn in the studio)"),
    "ZIS_3_76MM": (BP + "Squads/TeamWeapons/Soviet/Zis_76MM/Rus_TW_Zis3_76", "vehicle", "bunker gun, ZiS-3 shown"),
    "Nebelwerfer_150MM_TW": (BP + "Turrets/German/Medium/PanzerWerfer/IncendiarySalvo/Ger_Turret_Pz38tRockets_IncendiarySalvo",
                             "vehicle", "stand-in: no Nebelwerfer mesh, 15 cm rocket rack shown"),
    "Mortar_80MM": (BP + "Squads/TeamWeapons/WheeledMortar/BP_TW_Ger80MM_Mortar", "vehicle", ""),
    "Luch_85L": (BP + "Turrets/Russian/Medium/T34Turrets/T34_L/Rus_Turret_T34L", "vehicle",
                 "stand-in: unused weapon, T-34 laser turret shown"),
    "KT_28_76MM_T24": (BP + "Turrets/Russian/Medium/T28/Rus_Turret_T28", "vehicle",
                       "stand-in: no T-24 mesh, T-28 short 76 mm shown"),
    "QF_37In_94MM": (BP + "Turrets/EmbeddedTurrets/Flak88/RTS_BP_EmbTurret_88mmFlak", "vehicle",
                     "stand-in: no QF 3.7 in mesh, heavy flak shown"),
    "ML_20S_152MM_SU152": (BP + "GroundVehicles/TrackBasedVehicle/Rus_Heavy/ISU152/EmbTurret_ISU152", "vehicle",
                           "same ML-20S gun as the ISU-152"),
    "KS30_130MM_TW": (BP + "GroundVehicles/TrackBasedVehicle/Rus_Heavy/ISU130/EmbTurret_ISU130", "vehicle",
                      "stand-in: no KS-30 mesh, 130 mm S-26 shown"),
    "Kwk30_20MM_sdkfz221": (BP + "Turrets/German/Light/PZII_Turret/Ger_Turret_PZ_II_F", "vehicle",
                            "stand-in: same KwK 30, Panzer II turret shown"),
    "Hotchkiss_37MM_MS1": (BP + "GroundVehicles/TrackBasedVehicle/Rus_Light/MS1/Meshes/SM_MS1_Turret", "vehicle", ""),
    "ZIS_6_107MM_KV3": (BP + "Turrets/Russian/Heavy/KV3/Rus_EmbTurret_KV3_107MM", "vehicle", ""),
    "RoofGrenadeLauncher_30MM_Incendiary": (BP + "Squads/InfantryWeapons/German/GrenadeRifle/SM_Ger_InfantryWeapon_GrenadeRifle",
                                            "infantry", "the roof gunner's grenade rifle"),
    "RoofShrapnel": (BP + "Turrets/EmbInfantryTurrets/German/Ger_EIT_RoofShrapnel", "vehicle", ""),
    "HeavyRoofShrapnel": (BP + "Turrets/EmbInfantryTurrets/German/Ger_EIT_TwinRoofShrapnel", "vehicle", ""),
    "WallShrapnel": (BP + "Turrets/StandaloneTurrets/RusShrapnel/SM_Shrapnel_Case", "vehicle",
                     "wall turret is assembled in code; its gun case mesh shown, laid flat", {"pitch": -90.0}),
    "Ger_PitMG42_7_92MM": (BP + "Buildings/BuildingExpansions/GerPits/TwinMG42Pit/Turrets/Ger_BP_EmbTurret_TwinMG42",
                           "vehicle", ""),
    "Ampulomet_125MM": (BP + "Squads/InfantryWeapons/Russian/Ampulomet/SM_Rus_InfWeapon_Ampulomet", "infantry", ""),
    "PanzerSchreck_Pit": (BP + "Squads/InfantryWeapons/German/PanzerShrek/Mesh/SM_Ger_InfWeapon_PanzerShrek",
                          "infantry", "the pit gunner's Panzerschreck"),
    "PanzerSchreck_PzIIIM": (BP + "Squads/InfantryWeapons/German/PanzerShrek/Mesh/SM_Ger_InfWeapon_PanzerShrek",
                             "infantry", "the turret gunner's Panzerschreck"),
    "Raketenwerfer43_88MM": (BP + "Buildings/BuildingExpansions/GerPits/Meshes/Puppchen/SK_GerPuppchenPit_Gun",
                             "vehicle", ""),
    # Aircraft Blueprints of the new Soviet planes render untextured in the studio; their frame meshes do not.
    "ShVAK_20MM_Yak3": (BP + "Aircraft/RusAircraft/Yastreb/Mesh/SM_Yak3_Frame", "vehicle", ""),
    "UBS_12_7MM_Yak3": (BP + "Aircraft/RusAircraft/Yastreb/Mesh/SM_Yak3_Frame", "vehicle", ""),
    "GSh_23MM_MiG21": (BP + "Aircraft/RusAircraft/Molniya/Mesh/SM_MiG21_Frame", "vehicle", ""),
    "ShKAS_7_62MM_Su2": (BP + "Aircraft/RusAircraft/Ivanov/Mesh/SM_Su2_Frame", "vehicle", ""),
    "NS37_37MM_Su2": (BP + "Aircraft/RusAircraft/Ivanov/Mesh/SM_Su2_NS37Pod_Frame", "vehicle", "NS-37 gun pod"),
}
VEHICLES = BP + "GroundVehicles/TrackBasedVehicle/"
# Weapons whose embedded turret draws nothing (the gun is part of the hull mesh): the vehicle, framed on its gun.
MUZZLE_FRAME = {"zoom": 1.7, "anchor_x": 1.0, "anchor_y": 0.3}
# Mortars and howitzers sit on the roof or the rear deck: less zoom, framed on the top of the vehicle.
ROOF_FRAME = {"zoom": 1.0, "elevation": 28.0}
ROOF_WEAPONS = {"Mortar_120MM", "Mortar_40MM", "Mortar_100MM_JPzIVSiege", "Mortar_50MM_140Bunker", "Mortar_120MM_Hetzer",
                "sFH18_150MM_Bollwerk", "LeFH_Radixite_200MM"}
# The Brummbaer's short gun sits in the front plate: seen from the front quarter.
FRONT_FRAME = {"zoom": 1.3, "anchor_x": 1.0, "anchor_y": 0.3, "azimuth": 35.0}
FRONT_WEAPONS = {"StuH_200MM_DirectSiege"}
HULL_GUNS = {
    "Mortar_120MM": "Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_M",
    "Mortar_40MM": "Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T",
    "Pak42_L70_75MM": "Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70",
    "PzI_Bison_L60_50MM": "Ger_Light/PZ1_15cm/Ger_Vehicle_Pz1_15CM_DirectFire",
    "Ger_Twin40MM_Marder": "Ger_Light/Marder1/Ger_Vehicle_Marder_DualBarrel",
    "Mortar_100MM_JPzIVSiege": "Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70_Siege",
    "Pak42_L70_75MM_APCR": "Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70_Ambush",
    "StuH_200MM_DirectSiege": "Ger_Medium/Brumbar/Ger_Vehicle_Brummbar_DirectSiege",
    "TigerRail_100MM_Railgun": "Ger_Heavy/Tiger/RailBunker/Ger_Vehicle_TigerH1_Rail_RailBunker",
    "Mortar_50MM_140Bunker": "Ger_Light/SDKFZ-140/Bunker/Ger_Vehicle_SDKFZ-140_Bunker",
    "LeFH_Radixite_200MM": "Ger_Light/Wespe/Ger_Vehicle_Wespe_RadixiteHowitzer",
    "Pak43_88MM_APCR_Pfeil": "Ger_Heavy/JagdPanther/Pfeil/Ger_Vehicle_JagdPanther_Pfeil",
    "sFH18_150MM_Bollwerk": "Ger_Heavy/JagdPanther/Bollwerk/Ger_Vehicle_JagdPanther_Bollwerk",
    "Mortar_120MM_Hetzer": "Ger_Light/Hetzer/Mortar/Ger_Vehicle_Hetzer_Mortar",
}
for _weapon, _vehicle in HULL_GUNS.items():
    _frame = ROOF_FRAME if _weapon in ROOF_WEAPONS else FRONT_FRAME if _weapon in FRONT_WEAPONS else MUZZLE_FRAME
    OVERRIDES[_weapon] = (VEHICLES + _vehicle, "vehicle", "", _frame)
# Gun pits: the pit floor would fill the icon.
PIT_HIDE = {"hide": ["Turntable", "Floor", "Ground", "Concrete", "Sand"]}
# Materials that fail to compile because a Masks sampler has a colour default texture can be fixed in memory for the
# render: {material: replacement Masks texture}. Empty since M_RusStrike_Airframe was fixed and saved (2026-12-15).
FIX_DEFAULT_TEXTURES = {}
SKIP_PARTS = ("/WeaponPickups/", "/Sounds/", "/Sound/", "/Behaviours/", "/Maps/", "/GameUI/", "/Missions/", "/TechTree/",
              "/Environment/Items/")


def is_skipped(path):
    name = os.path.basename(path)
    return any(part in path for part in SKIP_PARTS) or name.startswith(("DT_", "DA_", "SW_", "S_"))


def rank(path):
    """Lower is better: the actor that holds just this weapon."""
    name = os.path.basename(path)
    if "/InfantryWeapons/" in path:
        return 0
    if "Turret" in name or "_EIT_" in name:
        return 1
    if "/TeamWeapons/" in path and ("BP_TW_" in name or "_TW_" in name) and "Squad" not in name:
        return 2
    if "/Aircraft/" in path:
        return 3
    if "/GroundVehicles/" in path or "/Environment/" in path:
        return 4
    return 9


def to_game_path(file_path):
    relative = file_path.split("Content/", 1)[1]
    return "/Game/" + relative[: -len(".uasset")]


def pick(weapon, usage):
    candidates = [p for p in usage["content"].get(weapon, []) if p.startswith("Content/RTS_Survival/")
                  and not is_skipped(p)]
    candidates = [p for p in candidates if rank(p) < 9]
    if not candidates:
        return None
    best = sorted(candidates, key=lambda p: (rank(p), len(p)))[0]
    return to_game_path(best), ("infantry" if rank(best) == 0 else "vehicle"), ""


def main():
    usage = json.loads((ROOT / "weapon_usage.json").read_text())
    jobs, unresolved = [], []
    for weapon in usage["need"]:
        if weapon == "DEFAULT_WEAPON":
            continue
        choice = OVERRIDES.get(weapon) or pick(weapon, usage)
        if choice is None:
            unresolved.append(weapon)
            continue
        asset, kind, note = choice[:3]
        job = {"name": weapon, "asset": asset, "kind": kind, "note": note}
        job.update(choice[3] if len(choice) > 3 else {})
        if weapon.endswith("_Pit") and "/Squads/TeamWeapons/" in asset:
            job.update(PIT_HIDE)
        jobs.append(job)
    (ROOT / "jobs.json").write_text(json.dumps({"jobs": jobs, "fix_default_textures": FIX_DEFAULT_TEXTURES,
                                                "pass_gap_seconds": 30.0}, indent=1))
    for job in jobs:
        print(f"{job['name']:<36} {job['kind']:<8} {job['asset'].split('/')[-1]}  {job['note']}")
    print(len(jobs), "jobs; unresolved:", unresolved)


if __name__ == "__main__":
    main()
