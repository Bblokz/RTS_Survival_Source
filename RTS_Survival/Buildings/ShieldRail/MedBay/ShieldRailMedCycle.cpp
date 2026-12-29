// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMedCycle.h"

namespace ShieldRailMedCyclePrivate
{
	// High enough for everybody to walk out under the bow.
	constexpr double WalkOutAngle = 124.0;
}

void FShieldRailMedCycle::Expect()
{
	M_Stage = EShieldRailMedStage::Coming;
}

void FShieldRailMedCycle::Abort()
{
	bM_IsUrgent = not M_Hood.GetIsOpen();
	bM_IsHealing = false;
	M_Stage = EShieldRailMedStage::Empty;
}

EShieldRailMedStep FShieldRailMedCycle::Advance(const double Seconds, const FShieldRailMedSigns& Signs)
{
	const EShieldRailMedStep Step = Decide(Signs);
	const bool bMayClose = M_Stage == EShieldRailMedStage::Treating && Signs.bIsUnderHood && Signs.bIsHoodFree;
	// Somebody else walks in under the canvas: out of the way at once.
	bM_IsUrgent |= M_Stage == EShieldRailMedStage::Treating && not Signs.bIsHoodFree;
	bM_IsUrgent &= not bMayClose;
	M_Hood.Advance(Seconds, bMayClose, bM_IsUrgent);
	bM_IsUrgent &= not M_Hood.GetIsOpen();
	bM_IsHealing = M_Stage == EShieldRailMedStage::Treating && (not bMayClose || M_Hood.GetIsClosed());
	return Step;
}

EShieldRailMedStep FShieldRailMedCycle::Decide(const FShieldRailMedSigns& Signs)
{
	if (M_Stage == EShieldRailMedStage::Empty)
	{
		return EShieldRailMedStep::None;
	}
	if (not Signs.bIsAlive || not Signs.bIsOrderOurs || (M_Stage == EShieldRailMedStage::Coming && Signs.bIsLost))
	{
		Abort();
		return EShieldRailMedStep::LetGo;
	}
	if (M_Stage == EShieldRailMedStage::Coming && Signs.bIsEverybodyInPlace)
	{
		M_Stage = EShieldRailMedStage::Treating;
		return EShieldRailMedStep::Settle;
	}
	if (M_Stage == EShieldRailMedStage::Treating && Signs.bIsWhole)
	{
		M_Stage = EShieldRailMedStage::Opening;
		return EShieldRailMedStep::None;
	}
	if (M_Stage == EShieldRailMedStage::Opening && M_Hood.GetAngle() <= ShieldRailMedCyclePrivate::WalkOutAngle)
	{
		M_Stage = EShieldRailMedStage::Empty;
		return EShieldRailMedStep::SendOut;
	}
	return EShieldRailMedStep::None;
}
