// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertData.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

const FVelbertDifficulty& UVelbertTuning::GetDifficulty(const ERTSGameDifficulty Difficulty) const
{
	static const FVelbertDifficulty Fallback;
	if (const FVelbertDifficulty* const Row = Difficulties.Find(Difficulty))
	{
		return *Row;
	}
	RTSFunctionLibrary::ReportError(TEXT("Velbert: the tuning asset has no row for this difficulty."));
	return Fallback;
}

FVelbertNumbers UVelbertTuning::MakeClock(const ERTSGameDifficulty Difficulty) const
{
	const FVelbertDifficulty& Row = GetDifficulty(Difficulty);
	FVelbertNumbers Numbers = Clock;
	Numbers.Guns.Shells += Row.ExtraShells;
	Numbers.Flights.EverySeconds *= Row.FlightPause;
	return Numbers;
}

int32 UVelbertTuning::GetPayout(const FVelbertState& State) const
{
	return State.CountStandingMills() * Payout.PerMill + (State.bIsLieBroken ? 0 : Payout.WhenLieHeld);
}

const FVelbertUnits* UVelbertForces::FindRepairedTanks(const ERTSFaction Faction) const
{
	if (const FVelbertUnits* const Row = RepairedTanks.Find(Faction))
	{
		return Row;
	}
	// Factions without a row of their own train like the Strike Division as well (TrainingLayoutDataAsset).
	return RepairedTanks.Find(ERTSFaction::GerStrikeDivision);
}

bool UVelbertLayout::TryGetPoint(const FName Id, FVector2D& OutPoint) const
{
	if (const FVector2D* const Point = Points.Find(Id))
	{
		OutPoint = *Point;
		return true;
	}
	RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Velbert: the layout has no point %s."), *Id.ToString()));
	return false;
}

const FVelbertPath* UVelbertLayout::FindPath(const FName Id) const
{
	const FVelbertPath* const Path = Paths.Find(Id);
	if (not Path)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Velbert: the layout has no path %s."), *Id.ToString()));
	}
	return Path;
}

const FVelbertCheckpoint* UVelbertCheckpoints::Find(const FName Name) const
{
	return Checkpoints.FindByPredicate([Name](const FVelbertCheckpoint& Row) { return Row.Name == Name; });
}
