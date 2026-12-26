// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawData.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Enemy/Convoy/ConvoyDefinition.h"
#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

const FWarsawDifficulty& UWarsawTuning::GetDifficulty(const ERTSGameDifficulty Difficulty) const
{
	static const FWarsawDifficulty Fallback;
	if (const FWarsawDifficulty* const Row = Difficulties.Find(Difficulty))
	{
		return *Row;
	}
	RTSFunctionLibrary::ReportError(TEXT("Warsaw: the tuning asset has no row for this difficulty."));
	return Fallback;
}

FWarsawNumbers UWarsawTuning::MakeClock(const ERTSGameDifficulty Difficulty) const
{
	FWarsawNumbers Numbers = Clock;
	Numbers.FullFoodSeconds /= FMath::Max(KINDA_SMALL_NUMBER, GetDifficulty(Difficulty).HungerSpeed);
	return Numbers;
}

int32 UWarsawTuning::GetPayout(const float SeedShare) const
{
	int32 Blueprints = 0;
	for (const FWarsawPayoutRow& Row : Payout)
	{
		if (SeedShare >= Row.FromSeedShare)
		{
			Blueprints = FMath::Max(Blueprints, Row.Blueprints);
		}
	}
	return Blueprints;
}

bool UWarsawLayout::TryGetPoint(const FName Id, FVector2D& OutPoint) const
{
	if (const FVector2D* const Point = Points.Find(Id))
	{
		OutPoint = *Point;
		return true;
	}
	RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Warsaw: the layout has no point %s."), *Id.ToString()));
	return false;
}

const FWarsawPath* UWarsawLayout::FindPath(const FName Id) const
{
	const FWarsawPath* const Path = Paths.Find(Id);
	if (not Path)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Warsaw: the layout has no path %s."), *Id.ToString()));
	}
	return Path;
}

const FWarsawCheckpoint* UWarsawCheckpoints::Find(const FName Name) const
{
	return Checkpoints.FindByPredicate([Name](const FWarsawCheckpoint& Row) { return Row.Name == Name; });
}
