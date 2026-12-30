// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDBurrowPlan.h"

#include "PDWormNumbers.h"

EPDBurrowPhase FPDBurrowPlan::Update(const FPDBurrowLook& Look, const float Seconds)
{
	M_PhaseSeconds += Seconds;
	M_SecondsWithoutPrey = Look.bHasPrey ? 0.f : M_SecondsWithoutPrey + Seconds;
	const EPDBurrowPhase Next = GetNextPhase(Look);
	if (Next != M_Phase)
	{
		M_Phase = Next;
		M_PhaseSeconds = 0.f;
	}
	return M_Phase;
}

EPDBurrowPhase FPDBurrowPlan::GetNextPhase(const FPDBurrowLook& Look) const
{
	using namespace PDWormNumbers::Burrower;
	const bool bStands = Look.SecondsStill >= StandSeconds;
	const bool bGoes = Look.bMustGo || Look.SecondsStill <= 0.f;
	if (Look.Hold == EPDBurrowHold::Out)
	{
		if (M_Phase == EPDBurrowPhase::Rises)
		{
			return M_PhaseSeconds >= RiseSeconds ? EPDBurrowPhase::Up : M_Phase;
		}
		return M_Phase == EPDBurrowPhase::Up ? M_Phase : EPDBurrowPhase::Rises;
	}
	if (Look.Hold == EPDBurrowHold::Under)
	{
		if (M_Phase == EPDBurrowPhase::Dives)
		{
			return M_PhaseSeconds >= DiveSeconds ? EPDBurrowPhase::Below : M_Phase;
		}
		return M_Phase == EPDBurrowPhase::Below ? M_Phase : EPDBurrowPhase::Dives;
	}
	switch (M_Phase)
	{
	case EPDBurrowPhase::Below:
		return Look.bHasPrey && bStands && not Look.bMustGo && Look.bIsFreeAbove ? EPDBurrowPhase::Rises : M_Phase;
	case EPDBurrowPhase::Rises:
		if (bGoes)
		{
			return EPDBurrowPhase::Dives;
		}
		return M_PhaseSeconds >= RiseSeconds ? EPDBurrowPhase::Up : M_Phase;
	case EPDBurrowPhase::Up:
		return bGoes || M_SecondsWithoutPrey >= WaitUpSeconds ? EPDBurrowPhase::Dives : M_Phase;
	case EPDBurrowPhase::Dives:
		return M_PhaseSeconds >= DiveSeconds ? EPDBurrowPhase::Below : M_Phase;
	default:
		return M_Phase;
	}
}
