// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldFreezeChainSettings.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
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
