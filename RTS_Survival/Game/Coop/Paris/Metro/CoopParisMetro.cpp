// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisMetro.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "CoopParisMetroPlace.h"
#include "RTS_Survival/Environment/Paris/ParisMetroStation.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisMetroPrivate
{
	constexpr int64 LookIntervalMs = 250;
	// After a pause of the match the time at the door must not jump.
	constexpr int64 LongestLookMs = 1000;
	// An empty door loses time at a third of the speed at which it was won.
	constexpr int64 LossDivisor = 3;
	// Half a minute of tries when something stands on every free place.
	constexpr int32 SpawnTries = 120;
}

void FCoopParisMetro::Start(UWorld& World, const FCoopParisMap& Map, const UCoopParisData& Data)
{
	M_World = &World;
	M_Door = Map.Metro;
	M_FindRadiusCm = Data.Metro.FindRadiusCm;
	M_HoldRadiusCm = Data.Metro.HoldRadiusCm;
	M_NeededMs = FMath::RoundToInt32(Data.Metro.HoldSeconds * CoopParis::MsPerSecond);
	if (const AParisMetroStation* const Station = Cast<AParisMetroStation>(Map.MetroActor.Get()))
	{
		M_Facing = (Station->GetRescueExitLocation() - Station->GetRescueInsideLocation()).GetSafeNormal2D().Rotation();
	}
	UClass* const SquadClass = Data.BurrowerSquad.LoadSynchronous();
	M_SquadClass.Reset(SquadClass);
	if (not SquadClass)
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: the squad of the last metro station did not load."));
	}
}

void FCoopParisMetro::Step(const int64 Now, const bool bIsLost)
{
	using namespace CoopParisMetroPrivate;
	const UWorld* const World = M_World.Get();
	const int64 Passed = Now - M_LastLookAt;
	if (not IsValid(World) || Passed < LookIntervalMs)
	{
		return;
	}
	M_LastLookAt = Now;
	if (M_State == ECoopParisMetroState::Freed)
	{
		SpawnMissing();
		return;
	}
	if (M_State == ECoopParisMetroState::Lost)
	{
		return;
	}
	const FCoopParisMetroSight Sight = CoopParisMetroPlace::Look(*World, M_Door, M_FindRadiusCm, M_HoldRadiusCm);
	if (Advance(Sight, FMath::Min(Passed, LongestLookMs), M_NeededMs, bIsLost))
	{
		M_MissingSquads = CoopParis::BothPlayers;
		M_SpawnTriesLeft = SpawnTries;
		SpawnMissing();
	}
}

bool FCoopParisMetro::Advance(const FCoopParisMetroSight& Sight, const int64 PassedMs, const int32 NeededMs,
                              const bool bIsLost)
{
	if (M_State == ECoopParisMetroState::Freed || M_State == ECoopParisMetroState::Lost)
	{
		return false;
	}
	if (bIsLost)
	{
		M_State = ECoopParisMetroState::Lost;
		return false;
	}
	const bool bIsUnknown = M_State == ECoopParisMetroState::Unknown;
	if (bIsUnknown && not Sight.bIsPlayerNear && not Sight.bIsInfantryAtDoor)
	{
		return false;
	}
	if (Sight.bIsEnemyAtDoor)
	{
		M_State = ECoopParisMetroState::Blocked;
		return false;
	}
	if (not Sight.bIsInfantryAtDoor)
	{
		M_State = ECoopParisMetroState::Found;
		const int64 Lost = PassedMs / CoopParisMetroPrivate::LossDivisor;
		M_HeldMs = static_cast<int32>(FMath::Max<int64>(0, M_HeldMs - Lost));
		return false;
	}
	M_HeldMs = static_cast<int32>(FMath::Min<int64>(NeededMs, M_HeldMs + PassedMs));
	const bool bIsFreed = M_HeldMs >= NeededMs;
	M_State = bIsFreed ? ECoopParisMetroState::Freed : ECoopParisMetroState::Opening;
	return bIsFreed;
}

void FCoopParisMetro::SpawnMissing()
{
	UWorld* const World = M_World.Get();
	UClass* const SquadClass = M_SquadClass.Get();
	if (M_MissingSquads == 0 || M_SpawnTriesLeft <= 0 || not IsValid(World) || not SquadClass)
	{
		return;
	}
	--M_SpawnTriesLeft;
	// The second player gets the squad while away too: the host keeps those units.
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		if ((M_MissingSquads & CoopParis::PlayerBit(Player)) == 0)
		{
			continue;
		}
		ASquadController* const Squad = CoopParisMetroPlace::Spawn(*World, *SquadClass, M_Door, M_Facing, Player, M_Squads);
		if (IsValid(Squad))
		{
			M_Squads.Add(Squad);
			M_MissingSquads &= ~CoopParis::PlayerBit(Player);
		}
	}
	if (M_MissingSquads != 0 && M_SpawnTriesLeft == 0)
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: no room at the last metro station for a rescued squad."));
	}
}

bool FCoopParisMetro::GetHasLivingBurrowers() const
{
	return M_Squads.ContainsByPredicate(&CoopParisMetroPlace::GetIsAlive);
}

void FCoopParisMetro::AddClasses(const UCoopParisData& Data, TArray<FString>& Paths)
{
	if (not Data.BurrowerSquad.IsNull())
	{
		Paths.AddUnique(Data.BurrowerSquad.ToSoftObjectPath().ToString());
	}
}

void FCoopParisMetro::ShowStation(const FCoopParisMap& Map, const bool bIsOpened)
{
	// A plain marker on the map has no door to show.
	if (AParisMetroStation* const Station = Cast<AParisMetroStation>(Map.MetroActor.Get()))
	{
		Station->SetOpened(bIsOpened);
	}
}
