// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

/** What the trench position map tests share: a straight trench laid by script, the ground under it, the radixite. */
namespace TrenchPositionTestHelpers
{
	inline constexpr float StraightLengthCm = 500.0f;
	// Digging is not what is tested.
	inline constexpr float FastDigSecondsPerMetre = 0.02f;
	// A trench end on the navigation mesh lies this close to where it was asked for.
	inline constexpr float GroundToleranceCm = 50.0f;
	inline const FVector NavigationProjectionExtent(500.0f, 500.0f, 1000.0f);

	inline bool TryProjectToNavigation(UWorld& World, const FVector& Location, FVector& OutLocation)
	{
		const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Projected;
		if (not IsValid(NavigationSystem) ||
			not NavigationSystem->ProjectPointToNavigation(Location, Projected, NavigationProjectionExtent))
		{
			return false;
		}
		OutLocation = Projected.Location;
		return true;
	}

	/** @return Whether a straight trench from Start along Yaw has navigation mesh under both of its ends. */
	inline bool GetIsGroundFreeForTrench(UWorld& World, const FVector& Start, const float Yaw, const float LengthCm,
	                                     FVector& OutStartOnGround)
	{
		const FVector End = Start + FRotator(0.0f, Yaw, 0.0f).Vector() * LengthCm;
		FVector EndOnGround;
		return TryProjectToNavigation(World, Start, OutStartOnGround) &&
			FVector::Dist2D(OutStartOnGround, Start) < GroundToleranceCm &&
			TryProjectToNavigation(World, End, EndOnGround) && FVector::Dist2D(EndOnGround, End) < GroundToleranceCm &&
			FMath::Abs(EndOnGround.Z - OutStartOnGround.Z) < GroundToleranceCm;
	}

	/** @return A cap, StraightCount straights of five metres and a cap, from Start along Yaw, at Start's height. */
	inline TArray<FFieldTrenchPiecePlacement> MakeStraightTrench(const FVector& Start, const float Yaw,
	                                                             const int32 StraightCount)
	{
		TArray<FFieldTrenchPiecePlacement> Pieces;
		FFieldTrenchOpenPort OpenPort;
		OpenPort.Location = FVector2D(Start);
		// The start cap joins a port facing back out of the trench.
		OpenPort.Yaw = FRotator::NormalizeAxis(Yaw + 180.0f);
		FFieldTrenchOpenPort UnusedExit;
		FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
		OpenPort.Yaw = Yaw;
		for (int32 StraightIndex = 0; StraightIndex < StraightCount; ++StraightIndex)
		{
			FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::Straight_500_A, 0, OpenPort,
			                                    Pieces.AddDefaulted_GetRef(), OpenPort);
		}
		FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
		for (FFieldTrenchPiecePlacement& Piece : Pieces)
		{
			Piece.Location.Z = Start.Z;
		}
		return Pieces;
	}

	/**
	 * @brief Spawns a straight trench of a player and starts digging it for free.
	 * @param DigSecondsPerMetre How fast it is dug; a large value leaves it undug for the test.
	 * @return The trench; null when it did not spawn.
	 */
	inline ARTSFieldTrench* SpawnStraightTrench(UWorld& World, const FVector& Start, const float Yaw,
	                                            const int32 StraightCount, const int32 Player,
	                                            const float DigSecondsPerMetre)
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ARTSFieldTrench* Trench = World.SpawnActor<ARTSFieldTrench>(
			ARTSFieldTrench::StaticClass(), FTransform(Start), SpawnParameters);
		if (not IsValid(Trench))
		{
			return nullptr;
		}
		Trench->SetDigSecondsPerMetre(DigSecondsPerMetre);
		Trench->StartConstruction(MakeStraightTrench(Start, Yaw, StraightCount), Player, {});
		return Trench;
	}

	inline bool GetIsFullyDug(const ARTSFieldTrench* Trench)
	{
		return IsValid(Trench) && Trench->GetPieceCount() > 0 && Trench->GetBuiltPieceCount() == Trench->GetPieceCount();
	}

	/** @return The middle of the trench's straight with this number (1 is the first), on the trench's centreline. */
	inline FVector GetStraightCentre(const FVector& Start, const float Yaw, const int32 StraightNumber)
	{
		return Start + FRotator(0.0f, Yaw, 0.0f).Vector() * (StraightLengthCm * (StraightNumber - 0.5f));
	}

	inline int32 GetPlayerRadixite(const UWorld& World)
	{
		const UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(&World);
		return IsValid(ResourceManager) ? ResourceManager->GetResourceAmount(ERTSResourceType::Resource_Radixite) : 0;
	}

	/** @brief The maps boot paused behind the start-game widget; starts them as the player's click does. */
	inline void StartGameIfWaiting(const UWorld& World)
	{
		ACPPController* Controller = FRTS_Statics::GetRTSController(&World);
		if (not IsValid(Controller))
		{
			return;
		}
		UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
		if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
		{
			StartGameControl->PlayerStartedGame();
		}
		if (Controller->GetIsGameOnPause())
		{
			Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}
}

#endif
