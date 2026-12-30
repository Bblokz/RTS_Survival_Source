// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

enum class EPDBurrowPhase : uint8
{
	// Travels under the ground, where nothing can hit it.
	Below,
	// On its way up: it can be hit and does not bite yet.
	Rises,
	Up,
	// On its way down: it can still be hit.
	Dives
};

/** What the Burrower sees when it decides. */
/** An ability may keep it where it is, whatever it sees. */
enum class EPDBurrowHold : uint8
{
	None,
	// Stays under the ground, or goes there.
	Under,
	// Comes up, or stays up: it cannot dive.
	Out
};

struct FPDBurrowLook
{
	bool bHasPrey = false;
	float SecondsStill = 0.f;
	// Nothing above it that it cannot break through.
	bool bIsFreeAbove = false;
	// It has an order that is not a fight, so it goes back down even while something blocks its way.
	bool bMustGo = false;
	EPDBurrowHold Hold = EPDBurrowHold::None;
};

/**
 * Decides when the Burrower comes up and goes down. Plain numbers and no engine, so that a test can run it; only the host
 * asks it. It counts its own time: the animation of a mesh that nobody sees may stand still.
 */
class RTS_SURVIVAL_API FPDBurrowPlan
{
public:
	/** Call on a fixed interval. */
	EPDBurrowPhase Update(const FPDBurrowLook& Look, float Seconds);

	EPDBurrowPhase GetPhase() const { return M_Phase; }
	/** @return Whether it comes or stands out of the ground; the animation follows this. */
	bool GetIsOut() const { return M_Phase == EPDBurrowPhase::Rises || M_Phase == EPDBurrowPhase::Up; }
	/** @return Whether something can hit it. */
	bool GetIsExposed() const { return M_Phase != EPDBurrowPhase::Below; }
	bool GetMayBite() const { return M_Phase == EPDBurrowPhase::Up; }

private:
	EPDBurrowPhase M_Phase = EPDBurrowPhase::Below;
	float M_PhaseSeconds = 0.f;
	float M_SecondsWithoutPrey = 0.f;

	EPDBurrowPhase GetNextPhase(const FPDBurrowLook& Look) const;
};
