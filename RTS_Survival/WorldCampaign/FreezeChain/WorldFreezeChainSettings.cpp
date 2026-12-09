// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldFreezeChainSettings.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/WorldCampaign/WorldCampaignMapScale.h"

namespace WorldFreezeChainDefaults
{
	// With a budget of 10 a turn and a quiet alert this is about two enemy turns of freeze.
	constexpr int32 RelayRebuildCost = 15;
	constexpr float FrozenCorridorHalfWidth = 260.f * WorldCampaignMapScale::DistanceScale;
	constexpr int32 BaseStrikes = 1;
	constexpr int32 FreezeStagesPerExtraStrike = 2;
	constexpr int32 MaxStrikes = 3;
	constexpr float RelayScale = 1.f;
	constexpr float RelaySideOffset = 150.f;
	// About three piece widths: wide enough to read as frozen ground and not as a puff of cloud.
	constexpr float FrostRoadWidth = 620.f;
	constexpr float FrostRoadZOffset = 7.f;
	// A little wider than the piece, so the relay is as easy to click as a mission piece.
	constexpr float RelayClickRadius = 85.f;
	// A volley every 20 seconds keeps the chain alive on the map without turning it into a light show.
	constexpr float RelayIdleVolleySeconds = 20.f;
	constexpr float RelayShotStaggerSeconds = 0.45f;
	constexpr float RelayShotFlightSeconds = 2.2f;
	constexpr float RelayShotArcHeightFactor = 0.45f;
	constexpr float RelayShotRoadAlpha = 0.7f;
	// The game's effects are made for units about 50 times the size of a map piece.
	constexpr float RelayMuzzleEffectScale = 0.03f;
	constexpr float RelayImpactEffectScale = 0.08f;
	// Same trail numbers as the battery fire mission, which were tuned on this map.
	constexpr float RelayTrailEffectScale = 1.f;
	constexpr float RelayTrailWidth = 12.f;
	const FLinearColor RelayTrailColor(0.86f, 0.92f, 1.f);
	const TCHAR* const RelayShellMeshPath = TEXT(
		"/Game/RTS_Survival/WorldCampaign/BatteryFire/SM_WorldMapShell.SM_WorldMapShell");
	const TCHAR* const RelayMuzzleEffectPath = TEXT(
		"/Game/RTS_Survival/SpecialEffects/AllExplosions/Niagara/Snow/NS_Explosion_Snow_1.NS_Explosion_Snow_1");
	const TCHAR* const RelayTrailEffectPath = TEXT(
		"/Game/RTS_Survival/Blueprints/ProjectilesAndShells/Projectiles/NS_75mmShell.NS_75mmShell");
	const TCHAR* const RelayImpactEffectPath = TEXT(
		"/Game/RTS_Survival/SpecialEffects/AllExplosions/Niagara/Snow/NS_Explosion_Snow_3.NS_Explosion_Snow_3");
	const TCHAR* const RelayLaunchSoundPath = TEXT(
		"/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/Brummbar/S_BrummbarFire.S_BrummbarFire");
	const TCHAR* const RelayFolder = TEXT("/Game/RTS_Survival/WorldCampaign/MapObjects/Enemy/FreezeRelay/");
}

UWorldFreezeChainSettings::UWorldFreezeChainSettings()
{
	namespace Defaults = WorldFreezeChainDefaults;
	bEnableFreezeChain = true;
	RelayRebuildCost = Defaults::RelayRebuildCost;
	FrozenCorridorHalfWidth = Defaults::FrozenCorridorHalfWidth;
	BaseStrikesOnFrozenGround = Defaults::BaseStrikes;
	FreezeStagesPerExtraStrike = Defaults::FreezeStagesPerExtraStrike;
	MaxStrikesPerMission = Defaults::MaxStrikes;
	RelayScale = Defaults::RelayScale;
	RelaySideOffset = Defaults::RelaySideOffset;
	FrostRoadWidth = Defaults::FrostRoadWidth;
	FrostRoadZOffset = Defaults::FrostRoadZOffset;
	RelayClickRadius = Defaults::RelayClickRadius;
	// A dug-in battery guard: riflemen, a machine gun, an anti-tank gun and two tanks.
	RelayGarrisonSquads = {
		ESquadSubtype::Squad_Rus_Mosin, ESquadSubtype::Squad_Rus_Mosin, ESquadSubtype::Squad_Rus_Maxim,
		ESquadSubtype::Squad_Rus_HazmatEngineers, ESquadSubtype::Squad_Rus_Maxim
	};
	RelayGarrisonVehicles = {ETankSubtype::Tank_T34_76, ETankSubtype::Tank_T70};
	bShowRelayFire = true;
	RelayIdleVolleySeconds = Defaults::RelayIdleVolleySeconds;
	RelayShotStaggerSeconds = Defaults::RelayShotStaggerSeconds;
	RelayShotFlightSeconds = Defaults::RelayShotFlightSeconds;
	RelayShotArcHeightFactor = Defaults::RelayShotArcHeightFactor;
	RelayShotRoadAlpha = Defaults::RelayShotRoadAlpha;
	RelayMuzzleOffset = FVector::ZeroVector;
	RelayShellMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Defaults::RelayShellMeshPath));
	RelayShellScale = 1.f;
	RelayMuzzleEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(Defaults::RelayMuzzleEffectPath));
	RelayMuzzleEffectScale = Defaults::RelayMuzzleEffectScale;
	RelayTrailEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(Defaults::RelayTrailEffectPath));
	RelayTrailEffectScale = Defaults::RelayTrailEffectScale;
	RelayTrailWidth = Defaults::RelayTrailWidth;
	RelayTrailColor = Defaults::RelayTrailColor;
	RelayImpactEffect = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(Defaults::RelayImpactEffectPath));
	RelayImpactEffectScale = Defaults::RelayImpactEffectScale;
	RelayLaunchSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(Defaults::RelayLaunchSoundPath));
	const FString Folder = Defaults::RelayFolder;
	RelayMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		Folder + TEXT("SM_WorldRelay_ColdMortar.SM_WorldRelay_ColdMortar")));
	RelayWreckMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
		Folder + TEXT("SM_WorldRelay_ColdMortar_Wreck.SM_WorldRelay_ColdMortar_Wreck")));
	FrostRoadMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		Folder + TEXT("M_WorldFrostCorridor.M_WorldFrostCorridor")));
}

int32 UWorldFreezeChainSettings::GetStrikeCountOnFrozenGround(const int32 FreezeStage) const
{
	const int32 ExtraStrikes = FreezeStagesPerExtraStrike > 0 ? FMath::Max(0, FreezeStage) / FreezeStagesPerExtraStrike : 0;
	return FMath::Clamp(BaseStrikesOnFrozenGround + ExtraStrikes, 0, FMath::Max(0, MaxStrikesPerMission));
}
