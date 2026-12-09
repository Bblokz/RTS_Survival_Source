// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FreezeStrikeSettings.h"

#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Engine/StaticMesh.h"

namespace FreezeStrikeDefaultAssets
{
	// Made by Source/Tools/FreezeStrike/setup_freeze_strike.py; missing until that script has run.
	const TCHAR* const FrostWarningArea = TEXT(
		"/Game/RTS_Survival/Materials/AimMaterials/TargetAreas/M_TargetArea_FreezeStrike.M_TargetArea_FreezeStrike");
	const TCHAR* const FrostShockwave = TEXT(
		"/Game/RTS_Survival/Materials/AimMaterials/TargetAreas/M_FreezeStrikeShockwave.M_FreezeStrikeShockwave");
	const TCHAR* const IcedGroundDecal = TEXT(
		"/Game/RTS_Survival/Materials/AimMaterials/TargetAreas/M_FreezeStrikeIcedGround.M_FreezeStrikeIcedGround");

	// Existing project assets.
	const TCHAR* const V2WarningArea = TEXT(
		"/Game/RTS_Survival/Materials/AimMaterials/TargetAreas/M_TargetArea_V2Rocket.M_TargetArea_V2Rocket");
	const TCHAR* const V2Shockwave = TEXT(
		"/Game/RTS_Survival/Materials/AimMaterials/TargetAreas/M_V2RocketShockwave.M_V2RocketShockwave");
	const TCHAR* const FrostDecalFallback = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Berlin/GroundZeroCrystal/M_GH_FrostDecal.M_GH_FrostDecal");
	const TCHAR* const SovietBombMesh = TEXT(
		"/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/BombMeshes/SM_BombRocket_Rus_3000.SM_BombRocket_Rus_3000");
	const TCHAR* const RocketSmokeTrail = TEXT(
		"/Game/RTS_Survival/SpecialEffects/ArmyVFX/Niagara/Projectiles/NS_Rocket_Smoke_1.NS_Rocket_Smoke_1");
	const TCHAR* const SnowExplosionLarge = TEXT(
		"/Game/RTS_Survival/SpecialEffects/AllExplosions/Niagara/Snow/NS_Explosion_Snow_1.NS_Explosion_Snow_1");
	const TCHAR* const SnowExplosionSmall = TEXT(
		"/Game/RTS_Survival/SpecialEffects/AllExplosions/Niagara/Snow/NS_Explosion_Snow_3.NS_Explosion_Snow_3");
	const TCHAR* const HeavyGunFireSound = TEXT(
		"/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/Brummbar/S_BrummbarFire.S_BrummbarFire");
	// Made by Source/Tools/ColdMortar/cold_mortar_build.py.
	const TCHAR* const MortarWreck = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/ColdMortar/Meshes/SM_RusColdMortar_Wreck.SM_RusColdMortar_Wreck");
	const TCHAR* const SirenSound = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Megaphone/Sound/S_SirenStart.S_SirenStart");
}

UFreezeStrikeSettings::UFreezeStrikeSettings()
{
	using namespace FreezeStrikeDefaultAssets;
	CategoryName = TEXT("Game");

	ShellMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(SovietBombMesh));
	ShellTrailEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(RocketSmokeTrail));

	WarningAreaMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(FrostWarningArea));
	WarningAreaMaterialFallback = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(V2WarningArea));
	WarningSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(SirenSound));

	MortarWreckMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(MortarWreck));
	MortarLaunchEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(SnowExplosionSmall));
	MortarLaunchSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(HeavyGunFireSound));

	ImpactEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(SnowExplosionLarge));
	ImpactRingEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(SnowExplosionSmall));
	ShockwaveMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(FrostShockwave));
	ShockwaveMaterialFallback = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(V2Shockwave));

	IcedGroundDecalMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(IcedGroundDecal));
	IcedGroundDecalMaterialFallback = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(FrostDecalFallback));
}
