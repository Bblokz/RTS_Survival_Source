#pragma once

#include "CoreMinimal.h"

#include "Technologies.generated.h"
// How to add a new technology:
// 1. Create a new enum value in ETechnology and define a matching name in GLOBAL_GetTechAsString.
// 2. Create a new class that inherits from UTechnologyEffect and configure/override subtype target arrays.
// Implement the per-unit ApplyOn..._Internal function for custom logic.
// 3. Add a new data entry in the DT_[faction]_Technologies datatable.
// 4. Derive a TEBP_Technology from the created cpp class and setup the properties.
// 5. VERY IMPORTANT: in the blueprint player controller class, add a new entry to the map from ETechnology to TEBP_Technology.
UENUM(Blueprintable, BlueprintType)
enum class ETechnology: uint8
{
	Tech_NONE,
	Tech_PzJager,
	Tech_LightCalibreApcr,
	Tech_LightTank_RadixiteArmor,
	Tech_LightTank_TrackImprovements,
	Tech_Barricades,
	Tech_LongRangeCalibration,
	Tech_Spalliners,
	Tech_AutoLoader,
	Tech_ScavengingSpeed UMETA(DisplayName = "Scavenging Speed"),
	Tech_ScavengingReward UMETA(DisplayName = "Scavenging Reward"),
	Tech_HarvesterCapacity UMETA(DisplayName = "Harvester Capacity"),
	Tech_HarvesterSpeed UMETA(DisplayName = "Harvester Speed"),
	Tech_RepairUpgrade UMETA(DisplayName = "Repair Upgrade"),
	Tech_AutoCannonDamage,
	Tech_FlameRange,
	Tech_FlameDamage,
	// Append only: researched techs are saved in player profiles by value.
	Tech_Tungsten88 UMETA(DisplayName = "Tungsten-Core 8.8"),
	Tech_StereoRangefinder UMETA(DisplayName = "Stereoscopic Rangefinder"),
	Tech_Assault_ShellHoist UMETA(DisplayName = "Heavy Shell Hoist"),
	Tech_HalfTrack_ArmoredBay UMETA(DisplayName = "Armoured Troop Bay"),
	Tech_Flak88_GroundRole UMETA(DisplayName = "Flak 88 Ground Role"),
	Tech_Infantry_Kit UMETA(DisplayName = "M42 Kit & Webbing"),
	Tech_Sniper_Ghillie UMETA(DisplayName = "Ghillie Suits"),
	Tech_Pioneer_Entrenching UMETA(DisplayName = "Entrenching Tools"),
	// Field modification kits: researched in a building expansion during a mission, never on the campaign tech tree,
	// never saved. See Global_GetIsFieldModificationKit.
	Tech_FieldKit_HatchGunnerMG42 UMETA(DisplayName = "Hatch MG 42 Gunner"),
	Tech_FieldKit_FastUnload UMETA(DisplayName = "Fast Unload Gear"),
	// Light Forge kits (2026-12-03). Reserved together so parallel kit sessions never touch the enum again.
	Tech_FieldKit_ElectricTurretDrive UMETA(DisplayName = "Electric Turret Drive"),
	Tech_FieldKit_RadixRepairCell UMETA(DisplayName = "Radixite Repair Cell"),
	Tech_FieldKit_RadixFuelInjection UMETA(DisplayName = "Radix Fuel Injection"),
	Tech_FieldKit_RoofGrenadeLauncher UMETA(DisplayName = "Roof Grenade Launcher"),
	// Scavenger squads get one extra soldier: a Burrower with an StG 44. Appended to keep the stored values.
	Tech_FieldKit_BurrowerStG44 UMETA(DisplayName = "Burrower StG 44"),
	// Three unkillable Scavenger repairmen stand outside every Light Steel Forge and Medium Tank Factory and repair
	// vehicles in range. Appended to keep the stored values.
	Tech_FieldKit_RecoveryCrews UMETA(DisplayName = "Recovery Crews"),
	// Campaign tech tree (2026-12-05): harvesters strip wrecks and crates with their saw. Appended to keep the stored
	// values; NOT a field kit, so it is saved like the techs above the kits.
	Tech_HarvesterScavenging UMETA(DisplayName = "Harvester Scavenging"),
	Tech_FieldKit_RoofShrapnel UMETA(DisplayName = "Roof Shrapnel Cannon"),
	// FG 42 and StG 44 get the Zeiss night optic with its infrared lamp (weapon mesh swap). Appended to keep the
	// stored values.
	Tech_FieldKit_ZeissOptics UMETA(DisplayName = "Zeiss Night Optics"),
	// Resistance riflemen fire Schiessbecher rifle grenades at high angle over walls. Appended to keep the stored values.
	Tech_FieldKit_RifleGrenadeVolley UMETA(DisplayName = "Schiessbecher Rifle Grenades"),
	// Panthers get the Sperber infrared lamp and its fake beam on the commander's cupola. Appended to keep the stored
	// values.
	Tech_FieldKit_SperberNightSight UMETA(DisplayName = "Sperber Night Sight"),
	// King Tigers and Jagdpanthers get the twin roof shrapnel cannon (concept RH_B). Appended to keep the stored values.
	Tech_FieldKit_HeavyRoofShrapnel UMETA(DisplayName = "Twin Roof Shrapnel Cannon"),
	// StuG III, Marder, Panzerjager I and Wespe carry a resistance rifleman who lobs rifle grenades at infantry.
	// Appended to keep the stored values.
	Tech_FieldKit_RifleGrenadeGunner UMETA(DisplayName = "Rifle-Grenade Gunner")
};

/** @return True for a field modification kit: mission-only, so it must never enter a campaign save or a card. */
static bool Global_GetIsFieldModificationKit(const ETechnology Tech)
{
	return Tech == ETechnology::Tech_FieldKit_HatchGunnerMG42
		|| Tech == ETechnology::Tech_FieldKit_FastUnload
		|| Tech == ETechnology::Tech_FieldKit_ElectricTurretDrive
		|| Tech == ETechnology::Tech_FieldKit_RadixRepairCell
		|| Tech == ETechnology::Tech_FieldKit_RadixFuelInjection
		|| Tech == ETechnology::Tech_FieldKit_RoofGrenadeLauncher
		|| Tech == ETechnology::Tech_FieldKit_BurrowerStG44
		|| Tech == ETechnology::Tech_FieldKit_RecoveryCrews
		|| Tech == ETechnology::Tech_FieldKit_RoofShrapnel
		|| Tech == ETechnology::Tech_FieldKit_ZeissOptics
		|| Tech == ETechnology::Tech_FieldKit_RifleGrenadeVolley
		|| Tech == ETechnology::Tech_FieldKit_SperberNightSight
		|| Tech == ETechnology::Tech_FieldKit_HeavyRoofShrapnel
		|| Tech == ETechnology::Tech_FieldKit_RifleGrenadeGunner;
}

static FString Global_GetTechAsString(const ETechnology Tech)
{
	switch (Tech)
	{
	case ETechnology::Tech_PzJager:
		return "Tech_PzJager";
	case ETechnology::Tech_LightCalibreApcr:
		return "Tech_LightCalibreApcr";
	case ETechnology::Tech_LightTank_RadixiteArmor:
		return "Tech_LightTank_RadixiteArmor";
	case ETechnology::Tech_LightTank_TrackImprovements:
		return "Tech_LightTank_TrackImprovements";
	case ETechnology::Tech_Barricades:
		return "Tech_Barricades";
	case ETechnology::Tech_LongRangeCalibration:
		return "Tech_LongRangeCalibration";
	case ETechnology::Tech_Spalliners:
		return "Tech_Spalliners";
	case ETechnology::Tech_AutoLoader:
		return "Tech_AutoLoader";
	case ETechnology::Tech_ScavengingSpeed:
		return "Tech_ScavengingSpeed";
	case ETechnology::Tech_ScavengingReward:
		return "Tech_ScavengingReward";
	case ETechnology::Tech_HarvesterCapacity:
		return "Tech_HarvesterCapacity";
	case ETechnology::Tech_HarvesterSpeed:
		return "Tech_HarvesterSpeed";
	case ETechnology::Tech_RepairUpgrade:
		return "Tech_RepairUpgrade";
	case ETechnology::Tech_AutoCannonDamage:
		return "Tech_AutoCannonDamage";
	case ETechnology::Tech_FlameRange:
		return "Tech_FlameRange";
	case ETechnology::Tech_FlameDamage:
		return "Tech_FlameDamage";
	case ETechnology::Tech_Tungsten88:
		return "Tech_Tungsten88";
	case ETechnology::Tech_StereoRangefinder:
		return "Tech_StereoRangefinder";
	case ETechnology::Tech_Assault_ShellHoist:
		return "Tech_Assault_ShellHoist";
	case ETechnology::Tech_HalfTrack_ArmoredBay:
		return "Tech_HalfTrack_ArmoredBay";
	case ETechnology::Tech_Flak88_GroundRole:
		return "Tech_Flak88_GroundRole";
	case ETechnology::Tech_Infantry_Kit:
		return "Tech_Infantry_Kit";
	case ETechnology::Tech_Sniper_Ghillie:
		return "Tech_Sniper_Ghillie";
	case ETechnology::Tech_Pioneer_Entrenching:
		return "Tech_Pioneer_Entrenching";
	case ETechnology::Tech_FieldKit_HatchGunnerMG42:
		return "Tech_FieldKit_HatchGunnerMG42";
	case ETechnology::Tech_FieldKit_FastUnload:
		return "Tech_FieldKit_FastUnload";
	case ETechnology::Tech_FieldKit_ElectricTurretDrive:
		return "Tech_FieldKit_ElectricTurretDrive";
	case ETechnology::Tech_FieldKit_RadixRepairCell:
		return "Tech_FieldKit_RadixRepairCell";
	case ETechnology::Tech_FieldKit_RadixFuelInjection:
		return "Tech_FieldKit_RadixFuelInjection";
	case ETechnology::Tech_FieldKit_RoofGrenadeLauncher:
		return "Tech_FieldKit_RoofGrenadeLauncher";
	case ETechnology::Tech_FieldKit_BurrowerStG44:
		return "Tech_FieldKit_BurrowerStG44";
	case ETechnology::Tech_FieldKit_RecoveryCrews:
		return "Tech_FieldKit_RecoveryCrews";
	case ETechnology::Tech_FieldKit_RoofShrapnel:
		return "Tech_FieldKit_RoofShrapnel";
	case ETechnology::Tech_FieldKit_ZeissOptics:
		return "Tech_FieldKit_ZeissOptics";
	case ETechnology::Tech_FieldKit_RifleGrenadeVolley:
		return "Tech_FieldKit_RifleGrenadeVolley";
	case ETechnology::Tech_FieldKit_SperberNightSight:
		return "Tech_FieldKit_SperberNightSight";
	case ETechnology::Tech_FieldKit_HeavyRoofShrapnel:
		return "Tech_FieldKit_HeavyRoofShrapnel";
	case ETechnology::Tech_FieldKit_RifleGrenadeGunner:
		return "Tech_FieldKit_RifleGrenadeGunner";
	case ETechnology::Tech_HarvesterScavenging:
		return "Tech_HarvesterScavenging";
	default: break;
	}
	return "Tech_NONE";
}

static FString Global_GetTechDisplayName(const ETechnology Tech)
{
	switch (Tech)
	{
		case ETechnology::Tech_PzJager:
			return "PzJager";
		case ETechnology::Tech_LightCalibreApcr:
			return "Light Calibre APCR";
		case ETechnology::Tech_LightTank_RadixiteArmor:
			return "Light Tank Radixite Armor";
		case ETechnology::Tech_LightTank_TrackImprovements:
			return "Light Tank Track Improvements";
		case ETechnology::Tech_Barricades:
			return "Barricades";
		case ETechnology::Tech_LongRangeCalibration:
			return "Long Range Calibration";
		case ETechnology::Tech_Spalliners:
			return "Spalliners";
		case ETechnology::Tech_AutoLoader:
			return "Auto Loader";
		case ETechnology::Tech_ScavengingSpeed:
			return "Scavenging Speed";
		case ETechnology::Tech_ScavengingReward:
			return "Scavenging Reward";
		case ETechnology::Tech_HarvesterCapacity:
			return "Harvester Capacity";
		case ETechnology::Tech_HarvesterSpeed:
			return "Harvester Speed";
		case ETechnology::Tech_RepairUpgrade:
			return "Repair Upgrade";
		case ETechnology::Tech_AutoCannonDamage:
			return "Auto Cannon Damage";
		case ETechnology::Tech_FlameRange:
			return "Flame Range";
		case ETechnology::Tech_FlameDamage:
			return "Flame Damage";
		case ETechnology::Tech_Tungsten88:
			return "Tungsten-Core 8.8";
		case ETechnology::Tech_StereoRangefinder:
			return "Stereoscopic Rangefinder";
		case ETechnology::Tech_Assault_ShellHoist:
			return "Heavy Shell Hoist";
		case ETechnology::Tech_HalfTrack_ArmoredBay:
			return "Armoured Troop Bay";
		case ETechnology::Tech_Flak88_GroundRole:
			return "Flak 88 Ground Role";
		case ETechnology::Tech_Infantry_Kit:
			return "M42 Kit & Webbing";
		case ETechnology::Tech_Sniper_Ghillie:
			return "Ghillie Suits";
		case ETechnology::Tech_Pioneer_Entrenching:
			return "Entrenching Tools";
		case ETechnology::Tech_FieldKit_HatchGunnerMG42:
			return "Hatch MG 42 Gunner";
		case ETechnology::Tech_FieldKit_FastUnload:
			return "Fast Unload Gear";
		case ETechnology::Tech_FieldKit_ElectricTurretDrive:
			return "Electric Turret Drive";
		case ETechnology::Tech_FieldKit_RadixRepairCell:
			return "Radixite Repair Cell";
		case ETechnology::Tech_FieldKit_RadixFuelInjection:
			return "Radix Fuel Injection";
		case ETechnology::Tech_FieldKit_RoofGrenadeLauncher:
			return "Roof Grenade Launcher";
		case ETechnology::Tech_FieldKit_BurrowerStG44:
			return "Burrower StG 44";
		case ETechnology::Tech_FieldKit_RecoveryCrews:
			return "Recovery Crews";
		case ETechnology::Tech_FieldKit_RoofShrapnel:
			return "Roof Shrapnel Cannon";
		case ETechnology::Tech_FieldKit_ZeissOptics:
			return "Zeiss Night Optics";
		case ETechnology::Tech_FieldKit_RifleGrenadeVolley:
			return "Schiessbecher Rifle Grenades";
		case ETechnology::Tech_FieldKit_SperberNightSight:
			return "Sperber Night Sight";
		case ETechnology::Tech_FieldKit_HeavyRoofShrapnel:
			return "Twin Roof Shrapnel Cannon";
		case ETechnology::Tech_FieldKit_RifleGrenadeGunner:
			return "Rifle-Grenade Gunner";
		case ETechnology::Tech_HarvesterScavenging:
			return "Harvester Scavenging";
		default:
			return "None";
	}
}
