// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerEffects.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderRegionMarks.h"

namespace WorldBuilderTriggerEffectsPrivate
{
	UPlayerResourceManager* GetWallet(const UObject& WorldContext, const uint8 Player)
	{
		return FRTSPlayers::HasMatchRoles() ? FRTSPlayerStates::GetResourceManagerOfPlayer(&WorldContext, Player)
		                                    : FRTS_Statics::GetPlayerResourceManager(&WorldContext);
	}

	/** @return The radius of the circle around the whole region. */
	float GetOuterRadius(const FWorldBuilderPoint& Region)
	{
		const bool bIsCircle = Region.Shape == EWorldBuilderRegionShape::Circle;
		return static_cast<float>(bIsCircle ? Region.HalfSize.X : Region.HalfSize.Size());
	}
}

void WorldBuilderTriggerEffects::GiveResources(const UObject& WorldContext, const FWorldBuilderTrigger& Trigger,
                                               const uint8 Player)
{
	if (not Trigger.GetGivesResources())
	{
		return;
	}
	UPlayerResourceManager* const Wallet = WorldBuilderTriggerEffectsPrivate::GetWallet(WorldContext, Player);
	if (not IsValid(Wallet))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not give resources, the player has no storage."));
		return;
	}
	const TPair<ERTSResourceType, int32> Gifts[] = {
		{ERTSResourceType::Resource_Radixite, Trigger.Radixite},
		{ERTSResourceType::Resource_Metal, Trigger.Metal},
		{ERTSResourceType::Resource_VehicleParts, Trigger.VehicleParts}
	};
	for (const TPair<ERTSResourceType, int32>& Gift : Gifts)
	{
		if (Gift.Value > 0)
		{
			// Whether all of it fits is up to the player.
			(void)Wallet->AddResource(Gift.Key, Gift.Value);
		}
	}
}

void WorldBuilderTriggerEffects::RevealRegion(UWorld& World, const UWorldBuilderTerrain& Terrain,
                                              const FWorldBuilderPoint& Region, const uint8 Player)
{
	constexpr double HeightCm = 200.0;
	const FVector Place(Region.Position, Terrain.GetGroundZ(FVector(Region.Position, 0.0)) + HeightCm);
	AGlobalAbilityVisionBubble* const Bubble = World.SpawnActor<AGlobalAbilityVisionBubble>(Place, FRotator::ZeroRotator);
	if (not IsValid(Bubble))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not reveal its region."));
		return;
	}
	Bubble->StartVision(WorldBuilderTriggerEffectsPrivate::GetOuterRadius(Region), WorldBuilderTriggerLimits::RevealSeconds, Player);
}

void WorldBuilderTriggerEffects::MarkObjective(UWorld& World, const FWorldBuilderMission& Mission,
                                               const FWorldBuilderTrigger& Trigger)
{
	const TActorIterator<AWorldBuilderRegionMarks> Marks(&World);
	if (Marks && Mission.Objectives.IsValidIndex(Trigger.StartedObjective))
	{
		Marks->ShowObjective(Mission, Mission.Objectives[Trigger.StartedObjective]);
	}
}

void WorldBuilderTriggerEffects::ShowMessage(const UWorld& World, const FWorldBuilderTrigger& Trigger)
{
	if (not Trigger.GetHasMessage())
	{
		return;
	}
	UPlayerPortraitManager* const Portraits = FRTS_Statics::GetPlayerPortraitManager(&World);
	if (not IsValid(Portraits))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not show its message."));
		return;
	}
	Portraits->PlayTextMessage(Trigger.Speaker, Trigger.Message);
}
