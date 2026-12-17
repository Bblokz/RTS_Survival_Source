// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Game/Players/Visibility/RTSVisibilityGrid.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

/** @brief Settings and world readers shared by the source files of the -HostVisibilityReadsValidate test. */
namespace HostVisibilityReadsValidatePrivate
{
	const TCHAR* const ValidateSwitch = TEXT("HostVisibilityReadsValidate");
	constexpr int32 ExitFrames = 30;
	constexpr float StartDelayGameSeconds = 5.f;
	constexpr double StartTimeoutRealSeconds = 240.0;
	// A tank joins the fog only after the start delay of its fog component.
	constexpr double SourcesTimeoutRealSeconds = 90.0;
	constexpr double ChangeTimeoutRealSeconds = 30.0;
	constexpr float TankSpawnLiftCm = 100.f;

	constexpr int32 PlayerOne = RTSPlayers::HumanPlayer;
	// Player 2 is the map's default AI enemy; the test makes it the second human.
	constexpr int32 SecondHuman = RTSPlayers::FirstAIPlayer;
	constexpr int32 AIPlayer = 3;
	// Has no units on the map: the AI player that still fights the second human while AIPlayer is its ally.
	constexpr int32 HostileAIPlayer = 4;
	// What an RTS component holds before its owner is set.
	constexpr int32 UnsetOwner = 222;
	// How far past the map's edge the off-map spot lies, as a fraction of the map's half extent from its centre.
	constexpr float OffMapExtentFactor = 1.5f;

	// A change in the world is in the grid after the next rebuild; the second one is the allowance.
	constexpr int32 RebuildsToFollow = 2;
	// A spot counts as inside or outside a vision circle only this many cells off its rim: the grid is exact to
	// under a cell and the tanks may roll a little between a rebuild and a check.
	constexpr float SourceMarginCells = 2.f;
	// How far "next to" another tank is; well inside a tank's vision radius.
	constexpr float NextToDistanceCm = 1500.f;
	constexpr int32 NextToDirections = 8;
	// Where on the map ground spots for the tanks are looked for, as fractions of the map's half extent.
	constexpr float SpotFractions[] = {-0.75f, -0.5f, -0.25f, 0.f, 0.25f, 0.5f, 0.75f};

	/** Whether the players in a mask see a spot, going by the vision circles themselves. */
	enum class EExpectedSight : uint8
	{
		Seen,
		Unseen,
		// Too close to the rim of a circle to say.
		Unclear
	};

	inline const TCHAR* GetSightName(const EExpectedSight ExpectedSight)
	{
		switch (ExpectedSight)
		{
		case EExpectedSight::Seen:
			return TEXT("seen");
		case EExpectedSight::Unseen:
			return TEXT("unseen");
		default:
			return TEXT("unclear");
		}
	}

	inline FVector2D To2D(const FVector& Location)
	{
		return FVector2D(Location.X, Location.Y);
	}

	inline UFowComp* GetParticipatingFowComp(const AFowManager* FowManager, const AActor* Tank)
	{
		UFowComp* FowComponent = IsValid(Tank) ? Tank->FindComponentByClass<UFowComp>() : nullptr;
		if (not IsValid(FowManager) || not IsValid(FowComponent) || not FowManager->GetIsFowParticipant(FowComponent))
		{
			return nullptr;
		}
		return FowComponent;
	}

	/**
	 * @param Location Spot to judge.
	 * @param ViewerBits Only circles of these players count.
	 * @param Grid Gives the cell size and the radius scale the grid stamps with.
	 * @return What the grid must say about the spot for those players, from the fog manager's circles.
	 */
	inline EExpectedSight GetExpectedSight(const AFowManager& FowManager, const URTSHostVisibilitySubsystem& Grid,
	                                const FVector2D& Location, const uint8 ViewerBits)
	{
		TArray<FRTSVisionSource> Sources;
		FowManager.AppendVisionSources(Sources);
		const float Margin = Grid.GetCellSize() * SourceMarginCells;
		bool bIsUnclear = false;
		for (const FRTSVisionSource& EachSource : Sources)
		{
			if ((FRTSPlayers::GetPlayerBit(EachSource.Owner) & ViewerBits) == 0)
			{
				continue;
			}
			const float Radius = EachSource.Radius * Grid.GetRadiusScale();
			const float Distance = static_cast<float>(FVector2D::Distance(EachSource.Location, Location));
			if (Distance <= Radius - Margin)
			{
				return EExpectedSight::Seen;
			}
			// Units of AI players are stamped with the full radius, units of people with the scaled one.
			bIsUnclear = bIsUnclear || Distance < FMath::Max(Radius, EachSource.Radius) + Margin;
		}
		return bIsUnclear ? EExpectedSight::Unclear : EExpectedSight::Unseen;
	}

	// ---- The rule without a grid, written out again: what the three functions answered before the grid ----

	inline bool GetIsHiddenOnlyByFog(const AActor& Actor)
	{
		using DeveloperSettings::GamePlay::FoW::TagUnitHiddenByFog;
		return Actor.GetActorEnableCollision() && Actor.Tags.Contains(TagUnitHiddenByFog);
	}

	inline bool GetIsVisibleToAIWithoutGrid(const AActor& Actor, const int32 TargetOwner)
	{
		using DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision;
		if (not FRTSPlayers::IsValidAIPlayer(TargetOwner))
		{
			return not Actor.IsHidden() && Actor.Tags.Contains(TagUnitInEnemyVision);
		}
		return not Actor.IsHidden() || GetIsHiddenOnlyByFog(Actor);
	}

	inline bool GetIsVisibleWithoutGrid(const AActor& Actor, const int32 TargetOwner, const int32 ViewerPlayer)
	{
		if (ViewerPlayer == PlayerOne)
		{
			return not Actor.IsHidden();
		}
		return GetIsVisibleToAIWithoutGrid(Actor, TargetOwner);
	}

	inline uint8 GetVisibleToMaskWithoutGrid(const AActor& Actor, const int32 TargetOwner)
	{
		uint8 Mask = 0;
		if (not Actor.IsHidden())
		{
			Mask |= RTSPlayers::HumanPlayerBit;
		}
		if (GetIsVisibleToAIWithoutGrid(Actor, TargetOwner))
		{
			Mask |= RTSPlayers::AIPlayersMask;
		}
		return Mask;
	}

	inline bool GetHasBit(const uint8 Mask, const int32 Player)
	{
		return (Mask & FRTSPlayers::GetPlayerBit(Player)) != 0;
	}

	inline AActor* SpawnTank(UWorld* World, const TCHAR* ClassPath, const FVector& GroundSpot, const int32 OwningPlayer)
	{
		UClass* TankClass = LoadClass<AActor>(nullptr, ClassPath);
		if (not IsValid(World) || not IsValid(TankClass))
		{
			return nullptr;
		}
		const FTransform SpawnTransform(FRotator::ZeroRotator, GroundSpot + FVector::UpVector * TankSpawnLiftCm);
		return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, TankClass, SpawnTransform,
		                                                 static_cast<uint8>(OwningPlayer));
	}

	/** @return Whether ground was found NextToDistanceCm from the anchor; tries a ring of directions in a fixed order. */
	inline bool TryFindGroundNextTo(const UObject* WorldContextObject, const FVector& Anchor, FVector& OutGround)
	{
		for (int32 DirectionIndex = 0; DirectionIndex < NextToDirections; ++DirectionIndex)
		{
			const float Angle = UE_TWO_PI * static_cast<float>(DirectionIndex) / static_cast<float>(NextToDirections);
			const FVector Spot = Anchor + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * NextToDistanceCm;
			if (GlobalAbilityHelpers::TryFindGroundLocation(WorldContextObject, Spot, OutGround))
			{
				return true;
			}
		}
		return false;
	}
}

#endif
