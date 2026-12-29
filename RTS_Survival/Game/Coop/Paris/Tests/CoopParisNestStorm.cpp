// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisNestStorm.h"

namespace CoopParisNestStormPrivate
{
	// With fewer guns the living roots take more off each hit than the group adds.
	constexpr int32 FewestFighting = 2;
	// Longer than the drive from either headquarters to the farthest crown.
	constexpr double MarchSeconds = 180.0;
}

ECoopParisStormStage FCoopParisNestStorm::GetNext(const ECoopParisStormStage Stage, const FCoopParisStormCount& Count,
                                                  const double Seconds)
{
	using namespace CoopParisNestStormPrivate;
	if (Stage == ECoopParisStormStage::Fight && Count.Fighting >= FewestFighting)
	{
		return ECoopParisStormStage::Fight;
	}
	if (Stage == ECoopParisStormStage::Fight)
	{
		// Out of the cover but whole: they collect themselves in front of the nest and go again.
		return Count.Fit >= FewestTanks ? ECoopParisStormStage::March : ECoopParisStormStage::Muster;
	}
	if (Stage == ECoopParisStormStage::March)
	{
		const bool bGivesUp = Count.Alive < FewestTanks || Seconds > MarchSeconds;
		const ECoopParisStormStage Otherwise = bGivesUp ? ECoopParisStormStage::Muster : ECoopParisStormStage::March;
		return Count.Assembled >= FewestTanks ? ECoopParisStormStage::Fight : Otherwise;
	}
	if (Count.FitAtNest >= FewestTanks)
	{
		return ECoopParisStormStage::Fight;
	}
	return Count.FitAnywhere >= FewestTanks ? ECoopParisStormStage::March : ECoopParisStormStage::Muster;
}

const TCHAR* FCoopParisNestStorm::GetName(const ECoopParisStormStage Stage)
{
	switch (Stage)
	{
	case ECoopParisStormStage::March:
		return TEXT("march");
	case ECoopParisStormStage::Fight:
		return TEXT("fight");
	default:
		return TEXT("muster");
	}
}

bool FCoopParisNestStorm::Step(const FCoopParisStormCount& Count, const double Now)
{
	const ECoopParisStormStage Next = GetNext(M_Stage, Count, Now - M_Since);
	if (Next == M_Stage)
	{
		return false;
	}
	M_Stage = Next;
	M_Since = Now;
	return true;
}

void FCoopParisNestStorm::Reset(const FString& Nest, const FVector& Place, const FVector& Assembly, const double Now)
{
	M_Stage = ECoopParisStormStage::Muster;
	M_Nest = Nest;
	M_Place = Place;
	M_Assembly = Assembly;
	M_Since = Now;
}
