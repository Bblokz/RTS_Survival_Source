// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawDeathTuning.h"

UWarsawDeathTuning::UWarsawDeathTuning()
{
	Phases.SetNum(static_cast<int32>(EWarsawDeathPhase::Count));
	FWarsawDeathPhaseNumbers& Pockets = Phases[static_cast<int32>(EWarsawDeathPhase::Pockets)];
	Pockets.ReachCm = 1400.f;
	Pockets.FrontCmPerSecond = 110.f;
	// The vault burns on its own clock: nothing may close the way to it.
	Phases[static_cast<int32>(EWarsawDeathPhase::Citadel)].bGrainGrows = false;
}

const FWarsawDeathPhaseNumbers& UWarsawDeathTuning::GetPhase(const EWarsawDeathPhase Phase) const
{
	static const FWarsawDeathPhaseNumbers Fallback;
	const int32 Index = static_cast<int32>(Phase);
	return Phases.IsValidIndex(Index) ? Phases[Index] : Fallback;
}
